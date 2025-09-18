#pragma once

#include <opencv2/opencv.hpp>
#include <open3d/Open3D.h>
#include <vector>
#include <string>
#include <memory>
#include <filesystem>

enum class CameraSide {
    BOTH,
    LEFT,
    RIGHT
};

enum class ImageType {
    RGB,
    GRAYSCALE,
    INFRARED
};

struct CameraSettings {
    int width = 1280;
    int height = 720;
    int fps = 30;
    std::string devicePath = "/dev/video0";
    ImageType imageType = ImageType::RGB;
    bool isBinocular = false;
    CameraSide processingSide = CameraSide::BOTH;
    bool enableFisheyeCorrection = false;
    bool useGStreamer = false;
    cv::Mat fisheyeMap1;
    cv::Mat fisheyeMap2;
};

class Scanner {
public:
    Scanner();
    ~Scanner();

    // Camera operations
    bool initializeCamera(int deviceId, const CameraSettings& settings);
    bool captureImage();
    cv::Mat getCurrentImage() const;
    bool setCameraSettings(const CameraSettings& settings);

    // 3D reconstruction operations
    bool addImageToReconstruction();
    bool reconstruct3DModel();
    bool saveModel(const std::string& filename);
    bool loadModel(const std::string& filename);

    // Visualization
    std::shared_ptr<open3d::geometry::TriangleMesh> getCurrentModel() const;

    // Camera settings
    CameraSettings getCurrentSettings() const { return currentSettings; }

    // Session management
    bool createSession(const std::string& sessionName);
    bool loadSession(const std::string& sessionName);
    bool saveCurrentSession();
    std::vector<std::string> getAvailableSessions() const;
    std::string getCurrentSession() const { return currentSession; }
    bool reconstructPhotogrammetricModel();
    bool reconstructStereoModel();

private:
    cv::VideoCapture camera;
    cv::Mat currentImage;
    std::vector<cv::Mat> capturedImages;
    std::shared_ptr<open3d::geometry::TriangleMesh> currentModel;
    CameraSettings currentSettings;
    bool isInitialized;
    std::string currentSession;
    std::filesystem::path sessionsDir;
    // Stereo calibration parameters
    cv::Mat K1, D1, K2, D2, R, T, Q;
    cv::Mat leftMap1, leftMap2, rightMap1, rightMap2;


    // Feature detection and matching
    std::vector<cv::KeyPoint> detectFeatures(const cv::Mat& image);
    cv::Mat computeDescriptors(const cv::Mat& image, std::vector<cv::KeyPoint>& keypoints);
    std::vector<cv::DMatch> matchFeatures(const cv::Mat& desc1, const cv::Mat& desc2);

    // 3D reconstruction helpers
    bool estimatePose(const std::vector<cv::KeyPoint>& keypoints1,
                     const std::vector<cv::KeyPoint>& keypoints2,
                     const std::vector<cv::DMatch>& matches,
                     cv::Mat& R, cv::Mat& t);

    // Image processing helpers
    cv::Mat processImage(const cv::Mat& input);
    bool setupFisheyeCorrection();
    cv::Mat splitBinocularImage(const cv::Mat& input, CameraSide side);

    // GStreamer helpers
    std::string createGStreamerPipeline(const CameraSettings& settings);
    bool setupCameraWithGStreamer(const CameraSettings& settings);
    bool setupCameraWithV4L2(const CameraSettings& settings);

    bool saveImage(const cv::Mat& image, const std::string& filename);
    bool loadImage(const std::string& filename, cv::Mat& image);

}; 