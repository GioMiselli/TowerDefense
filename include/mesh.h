// COSA FA:         classe Mesh delle slide LAB 9.2 (Assimp): tiene i vertici, gli indici e le texture
//                  di UNA mesh già letta da Assimp, li carica sulla GPU (VAO/VBO/EBO) e la disegna.
// DOVE SI COLLOCA: rendering, fase di setup (caricamento dati sulla GPU) + draw call.
// CON CHI PARLA:   viene creata da Model (model.h); usa Shader (shader_s.h) per impostare i sampler.
#ifndef MESH_H
#define MESH_H

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "shader_s.h"

#include <string>
#include <vector>

// Un vertice come lo vuole il vertex shader:
// location 0 = posizione, location 1 = normale, location 2 = coordinate texture (UV).
struct Vertex {
    glm::vec3 Position;
    glm::vec3 Normal;
    glm::vec2 TexCoords;
};

// Una texture caricata: id OpenGL, tipo ("texture_diffuse" / "texture_specular")
// e percorso (serve a Model per non caricare due volte la stessa immagine).
struct Texture {
    unsigned int id;
    std::string type;
    std::string path;
};

class Mesh {
public:
    // dati della mesh
    std::vector<Vertex>       vertices;
    std::vector<unsigned int> indices;
    std::vector<Texture>      textures;
    unsigned int VAO;

    // costruttore: copia i dati e li manda subito alla GPU
    Mesh(std::vector<Vertex> vertices, std::vector<unsigned int> indices, std::vector<Texture> textures)
    {
        this->vertices = vertices;
        this->indices = indices;
        this->textures = textures;
        setupMesh();
    }

    // Draw: collega ogni texture a una texture unit e la assegna al sampler
    // "material.texture_diffuseN" / "material.texture_specularN", poi disegna i triangoli.
    // Se la mesh non ha texture (come la rana) il ciclo non fa nulla: il colore lo decide lo shader.
    void Draw(Shader& shader)
    {
        unsigned int diffuseNr = 1;
        unsigned int specularNr = 1;
        for (unsigned int i = 0; i < textures.size(); i++)
        {
            glActiveTexture(GL_TEXTURE0 + i);   // attiva la texture unit i prima del bind
            std::string number;
            std::string name = textures[i].type;
            if (name == "texture_diffuse")
                number = std::to_string(diffuseNr++);
            else if (name == "texture_specular")
                number = std::to_string(specularNr++);

            shader.setInt(("material." + name + number).c_str(), i);  // sampler -> texture unit i
            glBindTexture(GL_TEXTURE_2D, textures[i].id);
        }

        // draw call: i vertici passano dal VAO al vertex shader, gli indici dicono quali formano i triangoli
        glBindVertexArray(VAO);
        glDrawElements(GL_TRIANGLES, static_cast<unsigned int>(indices.size()), GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);

        glActiveTexture(GL_TEXTURE0);   // ritorna alla unit 0 (la usa il resto del programma)
    }

private:
    unsigned int VBO, EBO;

    // setupMesh: crea VAO, VBO, EBO e descrive il layout di Vertex al vertex shader
    void setupMesh()
    {
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glGenBuffers(1, &EBO);

        glBindVertexArray(VAO);
        // VBO: copia i vertici dalla RAM alla memoria della GPU.
        // Le struct sono contigue in memoria, quindi &vertices[0] è un array di float ben formato.
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), &vertices[0], GL_STATIC_DRAW);

        // EBO: gli indici dei triangoli (Assimp condivide i vertici tra triangoli adiacenti)
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), &indices[0], GL_STATIC_DRAW);

        // location 0: posizione (3 float)
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
        // location 1: normale (3 float) -> offsetof trova dove inizia il campo dentro la struct
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
        // location 2: coordinate texture (2 float)
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));

        glBindVertexArray(0);
    }
};
#endif
