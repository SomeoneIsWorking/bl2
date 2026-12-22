// The push of the force fields. Include after surroundings.glsl.

const uint kMostFields = 64;
const uint kMostFieldShapes = 16;

struct ForceField {
  vec3 centre;
  uint levels; // a bit for each level whose particles and cloths it moves
  vec4 axes[3];
  uint first_shape;
  uint shapes; // it acts inside any of them
  uint on_fluid;
  uint on_cloth;
  vec3 constant;
  float radius; // 0 when only the shapes end it
  vec3 position_target;
  float fade;
  vec3 velocity_target;
  uint radial; // x is the way out from the centre, and there is no y or z
  vec4 position_by[3];
  vec4 velocity_by[3];
  vec4 falloff;
  vec4 falloff_squared;
};

layout(std430) readonly buffer FieldList { ForceField list[]; } gFields;

vec3 by_rows(vec4 rows[3], vec3 v) {
  return vec3(dot(rows[0].xyz, v), dot(rows[1].xyz, v), dot(rows[2].xyz, v));
}

bool inside(ForceField field, vec3 p) {
  for (uint i = 0; i < min(field.shapes, kMostFieldShapes); ++i) {
    vec3 unused;
    if (gap_to(gShapes.list[field.first_shape + i], p, unused) < 0) {
      return true;
    }
  }
  return false;
}

vec3 push_of(ForceField field, vec3 p, vec3 velocity) {
  vec3 from = by_rows(field.axes, p - field.centre);
  vec3 speed = by_rows(field.axes, velocity);
  float far = length(from);
  if (field.radius > 0 && far > field.radius) {
    return vec3(0);
  }
  vec3 way_out = far > 1.0e-6 ? from / far : vec3(0);
  if (field.radial != 0) {
    from = vec3(far, 0, 0);
    speed = vec3(dot(speed, way_out), 0, 0);
  }
  vec3 to_target = field.position_target - from;
  if (field.radial != 0) {
    to_target.yz = vec2(0);
  }
  vec3 push = field.constant + by_rows(field.position_by, to_target) +
              by_rows(field.velocity_by, field.velocity_target - speed);
  float r = length(to_target);
  push /= 1.0 + dot((field.falloff.xyz + field.falloff_squared.xyz * r) * r, vec3(1));
  push *= max(0.0, 1.0 - field.fade * far);
  if (field.radial != 0) {
    push = way_out * push.x;
  }
  return field.axes[0].xyz * push.x + field.axes[1].xyz * push.y + field.axes[2].xyz * push.z;
}

// Metres a second squared.
vec3 fields_push(vec3 p, vec3 velocity, uint level, bool cloth) {
  vec3 sum = vec3(0);
  for (uint i = 0; i < min(gStep.fields, kMostFields); ++i) {
    ForceField field = gFields.list[i];
    bool acts = level < 32 && (field.levels & (1u << level)) != 0 && (cloth ? field.on_cloth : field.on_fluid) != 0;
    if (acts && inside(field, p)) {
      sum += push_of(field, p, velocity);
    }
  }
  return sum;
}
