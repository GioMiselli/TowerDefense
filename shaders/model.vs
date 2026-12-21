#version 330 core
// Vertex shader dei modelli 3D, preso da Example 23 (shader.vs)
layout (location = 0) in vec3 aPos;       // Vertex.Position (mesh.h)
layout (location = 1) in vec3 aNormal;    // Vertex.Normal   (mesh.h)
// location 2 (TexCoords) non serve finché i modelli non hanno texture

out vec3 FragPos;
out vec3 Normal;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    // normal matrix: tiene le normali perpendicolari alla superficie anche con scale non uniformi
    Normal = mat3(transpose(inverse(model))) * aNormal;

    gl_Position = projection * view * vec4(FragPos, 1.0);
}
