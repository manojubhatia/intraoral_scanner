#include "open3dvisualizer.h"

Open3DVisualizer::Open3DVisualizer(QWidget *parent)
    : QWidget(parent) {
    // Nothing needed here
}

Open3DVisualizer::~Open3DVisualizer() {
    // Nothing to clean up
}

void Open3DVisualizer::setMesh(const std::shared_ptr<open3d::geometry::TriangleMesh>& newMesh) {
    mesh = newMesh;

    if (mesh && !mesh->vertices_.empty()) {
        open3d::visualization::DrawGeometries({mesh}, "3D Model Viewer");
    }
}
