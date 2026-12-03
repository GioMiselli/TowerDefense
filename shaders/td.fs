#version 330 core
out vec4 FragColor;

in vec2 TexCoord;

uniform vec3 color;           // colore pieno (griglia, o torri/nemici senza immagine)
uniform sampler2D texture1;   // immagine di torre/nemico
uniform bool useTexture;      // true = usa l'immagine, false = usa color

void main()
{
    if (useTexture) {
        FragColor = texture(texture1, TexCoord);
        if (FragColor.a < 0.1) discard;   // pixel trasparenti del png: non si disegnano
    } else {
        FragColor = vec4(color, 1.0);
    }
}
