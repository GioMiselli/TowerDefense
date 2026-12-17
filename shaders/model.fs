#version 330 core
// Fragment shader dei modelli 3D: Phong di Example 23 (shader.fs) reso TOON (lezione L07).
// FRAGMENT PROCESSING: per ogni frammento si calcolano ambient + diffuse + specular,
// poi diffuse e specular vengono "quantizzati" in pochi livelli -> fasce di colore piatte.
// Le righe che non vengono da Example 23 sono marcate [MODIFICA].
out vec4 FragColor;

struct Material {
    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
    float shininess;
};

struct Light {
    vec3 position;

    vec3 ambient;
    vec3 diffuse;
    vec3 specular;
};

in vec3 FragPos;
in vec3 Normal;

uniform vec3 viewPos;
uniform Material material;
uniform Light light;
uniform float alpha;   // [MODIFICA] opacità: 1 = torre piazzata, < 1 = anteprima semitrasparente

void main()
{
    // ambient
    vec3 ambient = light.ambient * material.ambient;

    // diffuse (Lambert: N·L)
    vec3 norm = normalize(Normal);
    vec3 lightDir = normalize(light.position - FragPos);
    float diff = max(dot(norm, lightDir), 0.0);

    // [MODIFICA] toon shading (L07): N·L quantizzato in 4 livelli discreti
    if      (diff > 0.95) diff = 1.0;
    else if (diff > 0.5)  diff = 0.7;
    else if (diff > 0.25) diff = 0.4;
    else                  diff = 0.1;

    vec3 diffuse = light.diffuse * (diff * material.diffuse);

    // specular (vettore riflesso + shininess)
    vec3 viewDir = normalize(viewPos - FragPos);
    vec3 reflectDir = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), material.shininess);
    spec = step(0.5, spec);   // [MODIFICA] riflesso netto (0 o 1), coerente con lo stile toon
    vec3 specular = light.specular * (spec * material.specular);

    vec3 result = ambient + diffuse + specular;
    FragColor = vec4(result, alpha);   // [MODIFICA] alpha al posto di 1.0 (usato dal blending)
}
