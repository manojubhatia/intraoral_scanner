#pragma once

#include <QWidget>
#include <memory>
#include <open3d/Open3D.h>

class Open3DVisualizer : public QWidget {
    Q_OBJECT

public:
    explicit Open3DVisualizer(QWidget *parent = nullptr);
    ~Open3DVisualizer();

    void setMesh(const std::shared_ptr<open3d::geometry::TriangleMesh>& mesh);

private:
    std::shared_ptr<open3d::geometry::TriangleMesh> mesh;
};
