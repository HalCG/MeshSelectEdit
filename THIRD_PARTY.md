# Third-party

## vcglib (`third_party/vcglib`)

- Upstream: https://github.com/cnr-isti-vclab/vcglib (devel snapshot)
- License: GPL-3.0 (see LICENSE / vcglib/LICENSE.txt)
- Used for MeshLab-equivalent:
  - Laplacian smooth: `vcg/complex/algorithms/smooth.h`
  - Quadric edge collapse: `vcg/complex/algorithms/local_optimization/tri_edge_collapse_quadric.h`
- Reference apps in-tree: `third_party/vcglib/apps/tridecimator`

MeshLab plugins themselves are not vendored (Qt / MeshDocument). Algorithms live in vcglib.

原理说明（Laplace / QEM、参数与源码对照）：[docs/网格平滑与简化原理.md](docs/网格平滑与简化原理.md)

## glfw (`third_party/glfw`)

- Upstream: https://github.com/glfw/glfw tag 3.4

## imgui (`third_party/imgui`)

- Upstream: https://github.com/ocornut/imgui tag v1.91.0
