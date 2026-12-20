#version 330 core
out vec4 FragColor;

uniform vec3  color;   // colore pieno (griglia, percorso, range, testo)
uniform float alpha;   // opacità: 1 = pieno, < 1 = trasparente (range, fascia del banner)

void main()
{
    FragColor = vec4(color, alpha);
}
