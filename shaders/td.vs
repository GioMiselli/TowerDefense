#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;   // solo il quad ce l'ha; la griglia no (vale 0,0)

out vec2 TexCoord;

uniform mat4 model;       // spazio griglia 
uniform mat4 projection;  // pixel 

void main()
{
    gl_Position = projection * model * vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
