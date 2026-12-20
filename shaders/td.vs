#version 330 core
layout (location = 0) in vec2 aPos;

uniform mat4 model;       // spazio griglia -> mondo (campo), oppure spazio testo -> pixel (HUD)
uniform mat4 view;        // mondo -> camera (identità per l'HUD)
uniform mat4 projection;  // camera -> clip (prospettica per il campo, ortografica in pixel per l'HUD)

void main()
{
    gl_Position = projection * view * model * vec4(aPos, 0.0, 1.0);
}
