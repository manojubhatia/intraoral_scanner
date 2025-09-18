#pragma once

#include <QMainWindow>
#include <QTimer>
#include <memory>
#include "open3dvisualizer.h" // Add this line
#include "scanner.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void updateCameraFeed();
    void captureImage();
    void startReconstruction();
    void saveModel();
    void loadModel();
    void updateCameraSettings();
    void updateCaptureMode();
    void updateCaptureInterval();
    void updateUI();
    void toggleGStreamer(bool enabled);
    void createNewSession();
    void loadExistingSession();
    void saveCurrentSession();

private:
    Ui::MainWindow *ui;
    std::unique_ptr<Scanner> scanner;
    QTimer *cameraTimer;
    QTimer *captureTimer;
    Open3DVisualizer *modelView;
    
    void setupConnections();
    void setupCamera();
}; 