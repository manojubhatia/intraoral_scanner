#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QImage>
#include <QPixmap>
#include <QTimer>
#include <QTime>
#include <QInputDialog>
#include <QLineEdit>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , scanner(std::make_unique<Scanner>())
    , cameraTimer(new QTimer(this))
    , captureTimer(new QTimer(this))
{
    ui->setupUi(this);
    modelView = new Open3DVisualizer(this); // Add this line
    ui->verticalLayout_2->addWidget(modelView); // Add this line
    setupConnections();
    setupCamera();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::setupConnections()
{
    // Camera feed update
    connect(cameraTimer, &QTimer::timeout, this, &MainWindow::updateCameraFeed);
    
    // Camera settings
    connect(ui->widthSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::updateCameraSettings);
    connect(ui->heightSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::updateCameraSettings);
    connect(ui->fpsSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::updateCameraSettings);
    connect(ui->imageTypeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::updateCameraSettings);
    connect(ui->binocularCheckBox, &QCheckBox::toggled, this, &MainWindow::updateCameraSettings);
    connect(ui->cameraSideComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::updateCameraSettings);
    connect(ui->fisheyeCheckBox, &QCheckBox::toggled, this, &MainWindow::updateCameraSettings);
    
    // Capture options
    connect(ui->manualCaptureRadio, &QRadioButton::toggled, this, &MainWindow::updateCaptureMode);
    connect(ui->periodicCaptureRadio, &QRadioButton::toggled, this, &MainWindow::updateCaptureMode);
    connect(ui->captureIntervalSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::updateCaptureInterval);
    
    // Buttons
    connect(ui->captureButton, &QPushButton::clicked, this, &MainWindow::captureImage);
    connect(ui->reconstructButton, &QPushButton::clicked, this, &MainWindow::startReconstruction);
    connect(ui->saveButton, &QPushButton::clicked, this, &MainWindow::saveModel);
    connect(ui->loadButton, &QPushButton::clicked, this, &MainWindow::loadModel);
    connect(ui->gstreamerCheckBox, &QCheckBox::toggled, this, &MainWindow::toggleGStreamer);
    connect(ui->newSessionButton, &QPushButton::clicked, this, &MainWindow::createNewSession);
    connect(ui->loadSessionButton, &QPushButton::clicked, this, &MainWindow::loadExistingSession);
    connect(ui->saveSessionButton, &QPushButton::clicked, this, &MainWindow::saveCurrentSession);
}

void MainWindow::setupCamera()
{
    // Initialize camera with default settings
    CameraSettings settings;
    settings.width = 2560;  // Default to binocular camera width
    settings.height = 720;  // Default to binocular camera height
    settings.fps = 30;
    settings.isBinocular = true;  // Default to true for your camera
    settings.useGStreamer = true;  // Use GStreamer by default

    if (!scanner->initializeCamera(0, settings)) {
        QMessageBox::warning(this, "Error", "Failed to initialize camera!");
    } else {
        // Set timer interval to match camera FPS
        cameraTimer->setInterval(1000 / settings.fps);
        cameraTimer->start();
    }
}

void MainWindow::updateCameraFeed()
{
    if (scanner->captureImage()) {
        cv::Mat frame = scanner->getCurrentImage();
        qDebug() << "Captured image size:" << frame.cols << "x" << frame.rows;
        if (!frame.empty()) {
            // Resize frame to fit the view while maintaining aspect ratio
            QSize viewSize = ui->cameraView->size();
            cv::Mat resized;
            cv::resize(frame, resized, cv::Size(viewSize.width(), viewSize.height()));
            
            cv::Mat rgb;
            cv::cvtColor(resized, rgb, cv::COLOR_BGR2RGB);
            
            QImage image(rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);
            ui->cameraView->setPixmap(QPixmap::fromImage(image));
        }
    }
}

void MainWindow::updateCameraSettings()
{
    CameraSettings settings = scanner->getCurrentSettings();
    
    // Update settings from UI
    settings.width = ui->widthSpinBox->value();
    settings.height = ui->heightSpinBox->value();
    settings.fps = ui->fpsSpinBox->value();
    settings.imageType = static_cast<ImageType>(ui->imageTypeComboBox->currentIndex());
    settings.isBinocular = ui->binocularCheckBox->isChecked();
    settings.processingSide = static_cast<CameraSide>(ui->cameraSideComboBox->currentIndex());
    settings.enableFisheyeCorrection = ui->fisheyeCheckBox->isChecked();
    
    // Apply new settings
    if (scanner->setCameraSettings(settings)) {
        // Update camera timer interval based on new FPS
        cameraTimer->setInterval(1000 / settings.fps);
    } else {
        QMessageBox::warning(this, "Error", "Failed to update camera settings!");
    }
}

void MainWindow::toggleGStreamer(bool enabled)
{
    CameraSettings settings = scanner->getCurrentSettings();
    settings.useGStreamer = enabled;
    
    if (scanner->setCameraSettings(settings)) {
        QMessageBox::information(this, "Success", "Camera backend switched successfully!");
    } else {
        QMessageBox::warning(this, "Error", "Failed to switch camera backend!");
    }
}

void MainWindow::updateCaptureMode()
{
    if (ui->manualCaptureRadio->isChecked()) {
        captureTimer->stop();
        ui->captureButton->setEnabled(true);
        ui->captureIntervalSpinBox->setEnabled(false);
    } else {
        ui->captureButton->setEnabled(false);
        ui->captureIntervalSpinBox->setEnabled(true);
        updateCaptureInterval();
    }
}

void MainWindow::updateCaptureInterval()
{
    if (ui->periodicCaptureRadio->isChecked()) {
        captureTimer->setInterval(ui->captureIntervalSpinBox->value() * 1000);
        captureTimer->start();
    }
}

void MainWindow::captureImage()
{
    if (scanner->addImageToReconstruction()) {
        ui->statusbar->showMessage("Image captured", 2000);  // Show message for 2 seconds
    } else {
        ui->statusbar->showMessage("Failed to capture image", 2000);
    }
}

void MainWindow::startReconstruction()
{
    if (scanner->getCurrentImage().empty()) {
        QMessageBox::warning(this, "Error", "No images available for reconstruction!");
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool success = false;
    int mode = ui->reconstructionModeComboBox->currentIndex();

    if (mode == 0) {
        success = scanner->reconstructStereoModel();
    } else if (mode == 1) {
        success = scanner->reconstructPhotogrammetricModel();
    } else {
        // fallback
        success = scanner->reconstruct3DModel();
    }

    QApplication::restoreOverrideCursor();

    if (success) {
        QMessageBox::information(this, "Success", "3D model reconstructed successfully!");
        ui->saveButton->setEnabled(true);
        modelView->setMesh(scanner->getCurrentModel());
    } else {
        QMessageBox::warning(this, "Error", "Failed to reconstruct 3D model!");
        ui->saveButton->setEnabled(false);
    }
}

void MainWindow::saveModel()
{
    if (!scanner->getCurrentModel() || scanner->getCurrentModel()->vertices_.empty()) {
        QMessageBox::warning(this, "Error", "No valid 3D model available to save!");
        return;
    }

    QString filename = QFileDialog::getSaveFileName(this,
        "Save 3D Model", "", "PLY Files (*.ply);;All Files (*)");
    
    if (!filename.isEmpty()) {
        // Ensure .ply extension
        if (!filename.endsWith(".ply", Qt::CaseInsensitive)) {
            filename += ".ply";
        }
        
        if (scanner->saveModel(filename.toStdString())) {
            QMessageBox::information(this, "Success", "Model saved successfully!");
        } else {
            QMessageBox::warning(this, "Error", "Failed to save model! Make sure the model has been reconstructed first.");
        }
    }
}

void MainWindow::loadModel()
{
    QString filename = QFileDialog::getOpenFileName(this,
        "Load 3D Model", "", "PLY Files (*.ply);;All Files (*)");
    
    if (!filename.isEmpty()) {
        if (scanner->loadModel(filename.toStdString())) {
            QMessageBox::information(this, "Success", "Model loaded successfully!");
            // Here you would typically update the 3D view with the loaded model
            modelView->setMesh(scanner->getCurrentModel()); // Add this line
        } else {
            QMessageBox::warning(this, "Error", "Failed to load model!");
        }
    }
}

void MainWindow::updateUI()
{
    // Update UI elements based on current state
    ui->captureButton->setEnabled(scanner->getCurrentImage().empty() == false);
    ui->reconstructButton->setEnabled(true); // Enable if we have at least 2 images
    ui->saveButton->setEnabled(scanner->getCurrentModel() != nullptr);
    ui->loadButton->setEnabled(true);
}

void MainWindow::createNewSession()
{
    bool ok;
    QString sessionName = QInputDialog::getText(this, "New Session",
                                              "Enter session name:", QLineEdit::Normal,
                                              "", &ok);
    
    if (ok && !sessionName.isEmpty()) {
        if (scanner->createSession(sessionName.toStdString())) {
            ui->statusbar->showMessage("New session created: " + sessionName, 2000);
        } else {
            QMessageBox::warning(this, "Error", "Failed to create session!");
        }
    }
}

void MainWindow::loadExistingSession()
{
    auto sessions = scanner->getAvailableSessions();
    if (sessions.empty()) {
        QMessageBox::information(this, "No Sessions", "No saved sessions found.");
        return;
    }

    // Convert std::vector<std::string> to QStringList
    QStringList sessionList;
    for (const auto& session : sessions) {
        sessionList << QString::fromStdString(session);
    }

    bool ok;
    QString sessionName = QInputDialog::getItem(this, "Load Session",
                                              "Select session to load:", 
                                              sessionList,
                                              0, false, &ok);
    
    if (ok && !sessionName.isEmpty()) {
        if (scanner->loadSession(sessionName.toStdString())) {
            ui->statusbar->showMessage("Session loaded: " + sessionName, 2000);
            // Enable reconstruction button since we have images
            ui->reconstructButton->setEnabled(true);
        } else {
            QMessageBox::warning(this, "Error", "Failed to load session!");
        }
    }
}

void MainWindow::saveCurrentSession()
{
    if (scanner->getCurrentSession().empty()) {
        QMessageBox::warning(this, "Error", "No active session to save!");
        return;
    }

    if (scanner->saveCurrentSession()) {
        ui->statusbar->showMessage("Session saved successfully", 2000);
    } else {
        QMessageBox::warning(this, "Error", "Failed to save session!");
    }
} 