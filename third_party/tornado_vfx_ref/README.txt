Tornado VFX Reference Attribution
=================================

Source package inspected: tornado_vfx.zip (Godot 4.4 project "tornado VFX", scene node_3d.tscn, shader whiteT.tres).

License status:
- The original ZIP package did not include an explicit LICENSE file.
- Therefore, NO raw meshes (.obj), textures (.tga/.png), or Godot scene/shader files from the package are redistributed in this repository.

Techniques adapted procedurally in C++ / OpenGL / GLSL 330:
- Multi-shell concentric funnel architecture (dark inner core, mid turquoise wind shell, outer bright white wind shell) inspired by "tornado Blue" in node_3d.tscn.
- Vertex shader dynamic lateral S-curve wobble and radial breathing wave along height adapted from whiteT.tres.
- Helical scrolling FBM noise with stepped cartoon thresholding and vertical top/bottom alpha gradient fade.
- Ground-contact spinning vortex base disc and orbiting debris/dust particles.
