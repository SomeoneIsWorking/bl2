// What particles and cloth collide with: the level, in cubes, and the shapes that move.

// A cube of the level: the triangles in it and a margin around it.
struct Brick {
  ivec3 cell;
  uint level; // kNone when the entry is empty
  uint first;
  uint count;
  uint pad0;
  uint pad1;
};

struct Triangle {
  vec4 corner;
  vec4 edge1;
  vec4 edge2;
};

// Where it is at the step's end: a line with a radius, or the inside of its planes.
struct Shape {
  vec3 centre;
  float radius;
  vec3 half_axis;
  uint first_plane;
  vec3 velocity;
  uint planes; // 0 for a line
  vec3 spin;
  uint levels; // a bit for each level it belongs to
};

layout(std430) readonly buffer BrickList { Brick list[]; } gBricks;
layout(std430) readonly buffer TriangleList { Triangle list[]; } gTriangles;
layout(std430) readonly buffer ShapeList { Shape list[]; } gShapes;
layout(std430) readonly buffer PlaneList { vec4 list[]; } gPlanes; // a normal, and its distance from the centre

bool find_brick(vec3 at, uint level, out uint first, out uint count) {
  first = 0;
  count = 0;
  ivec3 cell = ivec3(floor(at / gStep.brick_size));
  uint mask = gStep.brick_slots - 1;
  uint home = mixed(cell, level);
  for (uint step = 0; step < kMostWalked; ++step) {
    Brick brick = gBricks.list[(home + step) & mask];
    if (brick.level == kNone) {
      return false;
    }
    if (brick.level == level && brick.cell == cell) {
      first = brick.first;
      count = brick.count;
      return true;
    }
  }
  return false;
}

vec3 closest_on(Triangle t, vec3 p) {
  vec3 ab = t.edge1.xyz;
  vec3 ac = t.edge2.xyz;
  vec3 ap = p - t.corner.xyz;
  float d1 = dot(ab, ap);
  float d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) {
    return t.corner.xyz;
  }
  vec3 bp = ap - ab;
  float d3 = dot(ab, bp);
  float d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) {
    return t.corner.xyz + ab;
  }
  float vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) {
    return t.corner.xyz + ab * (d1 / (d1 - d3));
  }
  vec3 cp = ap - ac;
  float d5 = dot(ab, cp);
  float d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) {
    return t.corner.xyz + ac;
  }
  float vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) {
    return t.corner.xyz + ac * (d2 / (d2 - d6));
  }
  float va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 >= d3 && d5 >= d6) {
    return t.corner.xyz + ab + (ac - ab) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
  }
  float scale = 1.0 / (va + vb + vc);
  return t.corner.xyz + ab * (vb * scale) + ac * (vc * scale);
}

// Where along from + move * [0, 1] the path crosses the triangle, or 2.
float crossing(Triangle t, vec3 from, vec3 move) {
  vec3 h = cross(move, t.edge2.xyz);
  float a = dot(t.edge1.xyz, h);
  if (abs(a) < 1.0e-12) {
    return 2.0;
  }
  float f = 1.0 / a;
  vec3 s = from - t.corner.xyz;
  float u = f * dot(s, h);
  vec3 q = cross(s, t.edge1.xyz);
  float v = f * dot(move, q);
  float at = f * dot(t.edge2.xyz, q);
  return u < -1.0e-4 || v < -1.0e-4 || u + v > 1.0001 || at < 0 || at > 1 ? 2.0 : at;
}

// Seconds from where the shader is in the step to its end.
float gAfter = gStep.after;

bool meets(Shape shape, uint level) {
  return level < 32 && (shape.levels & (1u << level)) != 0;
}

vec3 centre_now(Shape shape) {
  return shape.centre - shape.velocity * gAfter;
}

// How far outside the shape `p` is, negative inside, and the way out.
float gap_to(Shape shape, vec3 p, out vec3 normal) {
  vec3 from = p - centre_now(shape);
  if (shape.planes == 0) {
    float along = dot(shape.half_axis, shape.half_axis);
    float t = along > 1.0e-12 ? clamp(dot(from, shape.half_axis) / along, -1.0, 1.0) : 0.0;
    vec3 apart = from - shape.half_axis * t;
    float far = length(apart);
    normal = far > 1.0e-6 ? apart / far : vec3(0, 1, 0);
    return far - shape.radius;
  }
  float gap = -1.0e9;
  normal = vec3(0, 1, 0);
  for (uint i = 0; i < min(shape.planes, uint(kMostWalked)); ++i) {
    vec4 plane = gPlanes.list[shape.first_plane + i];
    float out_by = dot(plane.xyz, from) - plane.w;
    if (out_by > gap) {
      gap = out_by;
      normal = plane.xyz;
    }
  }
  return gap;
}

vec3 velocity_at(Shape shape, vec3 p) {
  return shape.velocity + cross(shape.spin, p - centre_now(shape));
}
