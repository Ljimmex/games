layout(location=4) in uvec4 joints;
layout(location=5) in vec4 weights;
mat4 skinTransform() {
    return frame.bones[joints.x]*weights.x + frame.bones[joints.y]*weights.y
         + frame.bones[joints.z]*weights.z + frame.bones[joints.w]*weights.w;
}
