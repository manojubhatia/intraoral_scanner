#include "scanner.h"
#include <opencv2/features2d.hpp>
#include <opencv2/calib3d.hpp>
#include <open3d/Open3D.h>
#include <sstream>
#include <filesystem>

Scanner::Scanner() : currentModel(nullptr), isInitialized(false) {
    currentSettings = CameraSettings();
    sessionsDir = "sessions";
    std::filesystem::create_directories(sessionsDir);

    // Stereo intrinsics
    K1 = (cv::Mat_<double>(3,3) << 2036.5, 1.3, 583.4,
                                    0, 2028.6, 449.5,
                                    0, 0, 1);
    D1 = (cv::Mat_<double>(1,5) << -0.3863, 0.5091, -0.0011, 0.001, -2.6353);

    K2 = (cv::Mat_<double>(3,3) << 2036.5, 1.3, 583.4,
                                    0, 2028.6, 449.5,
                                    0, 0, 1);
    D2 = (cv::Mat_<double>(1,5) << -0.4256, 1.5578, -0.0023, 0.0005, -11.6757);

    // Stereo extrinsics
    R = (cv::Mat_<double>(3,3) << 0.9999, 0.0012, 0.0164,
                                -0.0011, 1.0, -0.0019,
                                -0.0164, 0.0019, 0.9999);
    T = (cv::Mat_<double>(3,1) << -85.9802, 0.0723, 1.1451);

    // Image size
    cv::Size size(1280, 720);

    // Stereo rectification
    cv::Mat R1, R2, P1, P2;
    cv::stereoRectify(K1, D1, K2, D2, size, R, T, R1, R2, P1, P2, Q);

    // Generate rectification maps
    cv::initUndistortRectifyMap(K1, D1, R1, P1, size, CV_16SC2, leftMap1, leftMap2);
    cv::initUndistortRectifyMap(K2, D2, R2, P2, size, CV_16SC2, rightMap1, rightMap2);
}

Scanner::~Scanner() {
    if (camera.isOpened()) {
        camera.release();
    }
}

std::string Scanner::createGStreamerPipeline(const CameraSettings& settings) {
    std::stringstream pipeline;
    pipeline << "v4l2src device=" << settings.devicePath << " ! "
             << "image/jpeg, width=" << settings.width 
             << ", height=" << settings.height 
             << ", framerate=" << settings.fps << "/1 ! "
             << "jpegdec ! videoconvert ! appsink";
    return pipeline.str();
}

bool Scanner::setupCameraWithGStreamer(const CameraSettings& settings) {
    std::string pipeline = createGStreamerPipeline(settings);
    return camera.open(pipeline, cv::CAP_GSTREAMER);
}

bool Scanner::setupCameraWithV4L2(const CameraSettings& settings) {
    if (!camera.open(settings.devicePath)) {
        return false;
    }

    camera.set(cv::CAP_PROP_FRAME_WIDTH, settings.width);
    camera.set(cv::CAP_PROP_FRAME_HEIGHT, settings.height);
    camera.set(cv::CAP_PROP_FPS, settings.fps);

    // Verify settings were applied
    int actualWidth = camera.get(cv::CAP_PROP_FRAME_WIDTH);
    int actualHeight = camera.get(cv::CAP_PROP_FRAME_HEIGHT);
    int actualFps = camera.get(cv::CAP_PROP_FPS);

    return (actualWidth == settings.width && 
            actualHeight == settings.height && 
            actualFps == settings.fps);
}

bool Scanner::initializeCamera(int deviceId, const CameraSettings& settings) {
    if (camera.isOpened()) {
        camera.release();
    }

    currentSettings = settings;
    
    bool success = false;
    if (settings.useGStreamer) {
        success = setupCameraWithGStreamer(settings);
    } else {
        success = setupCameraWithV4L2(settings);
    }

    if (success) {
        // Setup fisheye correction if enabled
        if (settings.enableFisheyeCorrection) {
            setupFisheyeCorrection();
        }
        isInitialized = true;
    }

    return success;
}

bool Scanner::setCameraSettings(const CameraSettings& settings) {
    if (!camera.isOpened()) {
        return false;
    }

    // Store current state
    bool wasOpen = camera.isOpened();
    if (wasOpen) {
        camera.release();
    }

    // Try to reinitialize with new settings
    bool success = initializeCamera(0, settings);
    
    if (!success && wasOpen) {
        // If reinitialization failed, try to restore previous settings
        initializeCamera(0, currentSettings);
    }

    return success;
}

bool Scanner::captureImage() {
    if (!camera.isOpened()) {
        return false;
    }

    cv::Mat rawImage;
    if (!camera.read(rawImage)) {
        return false;
    }

    // Process the image according to current settings
    currentImage = processImage(rawImage);
    return true;
}

cv::Mat Scanner::processImage(const cv::Mat& input) {
    cv::Mat processed = input.clone();

    // Apply fisheye correction if enabled
    if (currentSettings.enableFisheyeCorrection && !currentSettings.fisheyeMap1.empty()) {
        cv::remap(processed, processed, currentSettings.fisheyeMap1, currentSettings.fisheyeMap2,
                 cv::INTER_LINEAR, cv::BORDER_CONSTANT);
    }

    // Handle binocular image if enabled
    if (currentSettings.isBinocular) {
        processed = splitBinocularImage(processed, currentSettings.processingSide);
    }

    // Convert to appropriate image type
    switch (currentSettings.imageType) {
        case ImageType::GRAYSCALE:
            if (processed.channels() == 3) {
                cv::cvtColor(processed, processed, cv::COLOR_BGR2GRAY);
            }
            break;
        case ImageType::INFRARED:
            // Assuming the camera supports infrared capture
            if (processed.channels() == 3) {
                cv::cvtColor(processed, processed, cv::COLOR_BGR2GRAY);
            }
            break;
        default:
            break;
    }

    return processed;
}

bool Scanner::setupFisheyeCorrection() {
    // These parameters should be calibrated for your specific camera
    cv::Size imageSize(currentSettings.width, currentSettings.height);
    cv::Mat K = (cv::Mat_<double>(3,3) << 1000, 0, imageSize.width/2,
                                                 0, 1000, imageSize.height/2,
                                                 0, 0, 1);
    cv::Mat D = (cv::Mat_<double>(4,1) << 0.1, 0.1, 0.1, 0.1); // Distortion coefficients

    cv::fisheye::initUndistortRectifyMap(K, D, cv::Mat::eye(3, 3, CV_64F), K, imageSize,
                                        CV_32FC1, currentSettings.fisheyeMap1, currentSettings.fisheyeMap2);
    return true;
}

cv::Mat Scanner::splitBinocularImage(const cv::Mat& input, CameraSide side) {
    if (input.empty()) {
        return cv::Mat();
    }

    int halfWidth = input.cols / 2;
    cv::Mat result;

    switch (side) {
        case CameraSide::LEFT:
            result = input(cv::Rect(0, 0, halfWidth, input.rows));
            break;
        case CameraSide::RIGHT:
            result = input(cv::Rect(halfWidth, 0, halfWidth, input.rows));
            break;
        case CameraSide::BOTH:
            result = input;
            break;
    }

    return result;
}

cv::Mat Scanner::getCurrentImage() const {
    return currentImage;
}

std::vector<cv::KeyPoint> Scanner::detectFeatures(const cv::Mat& image) {
    std::vector<cv::KeyPoint> keypoints;
    auto detector = cv::SIFT::create();
    detector->detect(image, keypoints);
    return keypoints;
}

cv::Mat Scanner::computeDescriptors(const cv::Mat& image, std::vector<cv::KeyPoint>& keypoints) {
    cv::Mat descriptors;
    auto extractor = cv::SIFT::create();
    extractor->compute(image, keypoints, descriptors);
    return descriptors;
}

std::vector<cv::DMatch> Scanner::matchFeatures(const cv::Mat& desc1, const cv::Mat& desc2) {
    std::vector<cv::DMatch> matches;
    auto matcher = cv::DescriptorMatcher::create(cv::DescriptorMatcher::FLANNBASED);
    std::vector<std::vector<cv::DMatch>> knn_matches;
    matcher->knnMatch(desc1, desc2, knn_matches, 2);
    
    // Apply ratio test
    for (const auto& knn_match : knn_matches) {
        if (knn_match[0].distance < 0.7f * knn_match[1].distance) {
            matches.push_back(knn_match[0]);
        }
    }
    return matches;
}

bool Scanner::estimatePose(const std::vector<cv::KeyPoint>& keypoints1,
                          const std::vector<cv::KeyPoint>& keypoints2,
                          const std::vector<cv::DMatch>& matches,
                          cv::Mat& R, cv::Mat& t) {
    std::vector<cv::Point2f> points1, points2;
    for (const auto& match : matches) {
        points1.push_back(keypoints1[match.queryIdx].pt);
        points2.push_back(keypoints2[match.trainIdx].pt);
    }

    // Use 8-point algorithm for fundamental matrix
    cv::Mat F = cv::findFundamentalMat(points1, points2, cv::FM_8POINT);
    if (F.empty()) {
        return false;
    }

    // Extract essential matrix (assuming calibrated camera)
    cv::Mat K = (cv::Mat_<double>(3,3) << 1000, 0, 640, 0, 1000, 480, 0, 0, 1);
    cv::Mat E = K.t() * F * K;

    // Recover pose
    cv::recoverPose(E, points1, points2, K, R, t);
    return true;
}

bool Scanner::createSession(const std::string& sessionName) {
    if (sessionName.empty()) {
        return false;
    }

    // Create session directory
    auto sessionPath = sessionsDir / sessionName;
    if (!std::filesystem::create_directories(sessionPath)) {
        return false;
    }

    currentSession = sessionName;
    capturedImages.clear();
    return true;
}

bool Scanner::loadSession(const std::string& sessionName) {
    auto sessionPath = sessionsDir / sessionName;
    if (!std::filesystem::exists(sessionPath)) {
        return false;
    }

    currentSession = sessionName;
    capturedImages.clear();

    // Load all images from the session directory
    for (const auto& entry : std::filesystem::directory_iterator(sessionPath)) {
        if (entry.path().extension() == ".png") {
            cv::Mat image;
            if (loadImage(entry.path().string(), image)) {
                capturedImages.push_back(image);
            }
        }
    }

    return !capturedImages.empty();
}

bool Scanner::saveCurrentSession() {
    if (currentSession.empty()) {
        return false;
    }

    auto sessionPath = sessionsDir / currentSession;
    if (!std::filesystem::exists(sessionPath)) {
        std::filesystem::create_directories(sessionPath);
    }

    // Save all captured images
    for (size_t i = 0; i < capturedImages.size(); ++i) {
        std::string filename = (sessionPath / ("image_" + std::to_string(i) + ".png")).string();
        if (!saveImage(capturedImages[i], filename)) {
            return false;
        }
    }

    return true;
}

std::vector<std::string> Scanner::getAvailableSessions() const {
    std::vector<std::string> sessions;
    for (const auto& entry : std::filesystem::directory_iterator(sessionsDir)) {
        if (entry.is_directory()) {
            sessions.push_back(entry.path().filename().string());
        }
    }
    return sessions;
}

bool Scanner::saveImage(const cv::Mat& image, const std::string& filename) {
    return cv::imwrite(filename, image);
}

bool Scanner::loadImage(const std::string& filename, cv::Mat& image) {
    image = cv::imread(filename);
    return !image.empty();
}

bool Scanner::addImageToReconstruction() {
    if (!isInitialized || currentImage.empty()) {
        return false;
    }

    // Process the image based on current settings
    cv::Mat processedImage = currentImage.clone();
    
    /*if (currentSettings.isBinocular) {
        // Split binocular image if needed
        if (currentSettings.processingSide != CameraSide::BOTH) {
            int halfWidth = processedImage.cols / 2;
            if (currentSettings.processingSide == CameraSide::LEFT) {
                processedImage = processedImage(cv::Rect(0, 0, halfWidth, processedImage.rows));
            } else {
                processedImage = processedImage(cv::Rect(halfWidth, 0, halfWidth, processedImage.rows));
            }
        }
    }*/

    // Apply fisheye correction if enabled
    if (currentSettings.enableFisheyeCorrection) {
        // Apply fisheye correction here
        // This is a placeholder for actual fisheye correction implementation
    }

    // Store the processed image for reconstruction
    capturedImages.push_back(processedImage);

    // Save the image if we're in a session
    if (!currentSession.empty()) {
        auto sessionPath = sessionsDir / currentSession;
        std::string filename = (sessionPath / ("image_" + std::to_string(capturedImages.size() - 1) + ".png")).string();
        saveImage(processedImage, filename);
    }

    return true;
}

bool Scanner::reconstructStereoModel() {
    if (capturedImages.empty()) return false;

    auto pointCloud = std::make_shared<open3d::geometry::PointCloud>();

    for (const auto& image : capturedImages) {
        int width = image.cols;
        int height = image.rows;

        // Split left and right
        cv::Mat left = image(cv::Rect(0, 0, width/2, height));
        cv::Mat right = image(cv::Rect(width/2, 0, width/2, height));

        // Rectify
        cv::Mat leftGray, rightGray;
        cv::cvtColor(left, leftGray, cv::COLOR_BGR2GRAY);
        cv::cvtColor(right, rightGray, cv::COLOR_BGR2GRAY);

        cv::Mat leftRect, rightRect;
        cv::remap(leftGray, leftRect, leftMap1, leftMap2, cv::INTER_LINEAR);
        cv::remap(rightGray, rightRect, rightMap1, rightMap2, cv::INTER_LINEAR);

        // Disparity
        auto stereo = cv::StereoSGBM::create(0, 128, 5);
        cv::Mat disp, depthMap;
        stereo->compute(leftRect, rightRect, disp);
        disp.convertTo(disp, CV_32F, 1.0/16.0);

        // Reproject
        cv::reprojectImageTo3D(disp, depthMap, Q);

        for (int y = 0; y < depthMap.rows; ++y) {
            for (int x = 0; x < depthMap.cols; ++x) {
                cv::Vec3f pt = depthMap.at<cv::Vec3f>(y, x);
                if (cv::checkRange(pt)) {
                    pointCloud->points_.emplace_back(pt[0], pt[1], pt[2]);

                    cv::Vec3b color = left.at<cv::Vec3b>(y, x);
                    pointCloud->colors_.emplace_back(color[2]/255.0, color[1]/255.0, color[0]/255.0);
                }
            }
        }
    }

    pointCloud->EstimateNormals();

    currentModel = std::get<0>(open3d::geometry::TriangleMesh::CreateFromPointCloudPoisson(*pointCloud, 6));
    currentModel->RemoveDuplicatedVertices();
    currentModel->ComputeVertexNormals();

    return !currentModel->vertices_.empty();
}

bool Scanner::reconstructPhotogrammetricModel() {
    if (capturedImages.size() < 2) return false;

    auto pointCloud = std::make_shared<open3d::geometry::PointCloud>();

    for (size_t i = 0; i < capturedImages.size() - 1; ++i) {
        const cv::Mat& img1 = capturedImages[i];
        const cv::Mat& img2 = capturedImages[i + 1];

        std::vector<cv::KeyPoint> kp1 = detectFeatures(img1);
        std::vector<cv::KeyPoint> kp2 = detectFeatures(img2);
        cv::Mat desc1 = computeDescriptors(img1, kp1);
        cv::Mat desc2 = computeDescriptors(img2, kp2);

        std::vector<cv::DMatch> matches = matchFeatures(desc1, desc2);

        if (matches.size() < 8) continue;  // not enough

        cv::Mat R, t;
        if (!estimatePose(kp1, kp2, matches, R, t)) continue;

        std::vector<cv::Point2f> pts1, pts2;
        for (const auto& m : matches) {
            pts1.push_back(kp1[m.queryIdx].pt);
            pts2.push_back(kp2[m.trainIdx].pt);
        }

        cv::Mat K = (cv::Mat_<double>(3, 3) << 1000, 0, 640, 0, 1000, 480, 0, 0, 1);
        cv::Mat proj1 = K * cv::Mat::eye(3, 4, CV_64F);

        cv::Mat Rt;
        cv::hconcat(R, t, Rt);
        cv::Mat proj2 = K * Rt;

        cv::Mat points4D;
        cv::triangulatePoints(proj1, proj2, pts1, pts2, points4D);

        for (int i = 0; i < points4D.cols; ++i) {
            cv::Mat col = points4D.col(i);
            col /= col.at<float>(3);  // normalize

            cv::Point3f p3d(
                col.at<float>(0),
                col.at<float>(1),
                col.at<float>(2));

            pointCloud->points_.emplace_back(p3d.x, p3d.y, p3d.z);

            // Use color from first image
            const cv::Vec3b& color = img1.at<cv::Vec3b>(kp1[matches[i].queryIdx].pt);
            pointCloud->colors_.emplace_back(color[2]/255.0, color[1]/255.0, color[0]/255.0);
        }
    }

    pointCloud->EstimateNormals();
    currentModel = std::get<0>(open3d::geometry::TriangleMesh::CreateFromPointCloudPoisson(*pointCloud, 6));
    currentModel->RemoveDuplicatedVertices();
    currentModel->ComputeVertexNormals();

    return !currentModel->vertices_.empty();
}

bool Scanner::reconstruct3DModel() {
    if (capturedImages.empty()) {
        return false;
    }

    if (currentSettings.isBinocular) {
        return reconstructStereoModel();
    } else {
        return reconstructPhotogrammetricModel();
    }
}

bool Scanner::saveModel(const std::string& filename) {
    if (!currentModel) {
        return false;
    }
    return open3d::io::WriteTriangleMesh(filename, *currentModel);
}

bool Scanner::loadModel(const std::string& filename) {
    currentModel = std::make_shared<open3d::geometry::TriangleMesh>();
    return open3d::io::ReadTriangleMesh(filename, *currentModel);
}

std::shared_ptr<open3d::geometry::TriangleMesh> Scanner::getCurrentModel() const {
    return currentModel;
} 