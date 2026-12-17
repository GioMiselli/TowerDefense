// COSA FA:         classe Model delle slide LAB 9.2: legge un file 3D (.obj) con Assimp, visita
//                  i nodi della scena (processNode) e converte ogni aiMesh in una Mesh (processMesh).
// DOVE SI COLLOCA: rendering, fase di setup (caricamento del modello) + draw call di tutte le sue mesh.
// CON CHI PARLA:   usa Mesh (mesh.h), Assimp, stb_image (per le texture); usato da TowerDefense.cpp.
#ifndef MODEL_H
#define MODEL_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "stb_image.h"
#include "mesh.h"
#include "shader_s.h"

#include <cstring>
#include <iostream>
#include <string>
#include <vector>

unsigned int TextureFromFile(const char* path, const std::string& directory);

class Model {
public:
    std::vector<Texture> textures_loaded;  // texture già caricate: evita di caricarle due volte
    std::vector<Mesh>    meshes;
    std::string directory;                 // cartella del .obj: le texture si cercano lì

    // costruttore: carica subito il modello. std::string const& (non char*) per accettare
    // le stringhe letterali (vedi "Problemi tipici" della guida di importazione).
    Model(std::string const& path)
    {
        loadModel(path);
    }

    // disegna tutte le mesh del modello con lo stesso shader
    void Draw(Shader& shader)
    {
        for (unsigned int i = 0; i < meshes.size(); i++)
            meshes[i].Draw(shader);
    }

private:
    // loadModel: Assimp legge il file e lo trasforma in una aiScene (albero di nodi + mesh)
    void loadModel(std::string const& path)
    {
        Assimp::Importer importer;
        // Triangulate: tutto diventa triangoli. GenSmoothNormals: crea normali solo se mancano.
        // FlipUVs: in OpenGL la v delle texture va dal basso verso l'alto.
        const aiScene* scene = importer.ReadFile(path,
            aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_FlipUVs | aiProcess_CalcTangentSpace);
        if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
        {
            std::cout << "ERROR::ASSIMP:: " << importer.GetErrorString() << std::endl;
            return;
        }
        directory = path.substr(0, path.find_last_of('/'));   // percorsi sempre con '/'

        processNode(scene->mRootNode, scene);
        std::cout << "Modello caricato: " << path << " (" << meshes.size() << " mesh)" << std::endl;
    }

    // processNode: ricorsiva. Ogni nodo contiene indici verso scene->mMeshes; poi si scende nei figli.
    void processNode(aiNode* node, const aiScene* scene)
    {
        for (unsigned int i = 0; i < node->mNumMeshes; i++)
        {
            aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
            meshes.push_back(processMesh(mesh, scene));
        }
        for (unsigned int i = 0; i < node->mNumChildren; i++)
            processNode(node->mChildren[i], scene);
    }

    // processMesh: copia vertici, indici e texture di una aiMesh nelle nostre struct
    Mesh processMesh(aiMesh* mesh, const aiScene* scene)
    {
        std::vector<Vertex> vertices;
        std::vector<unsigned int> indices;
        std::vector<Texture> textures;

        // vertici
        for (unsigned int i = 0; i < mesh->mNumVertices; i++)
        {
            Vertex vertex;
            vertex.Position = glm::vec3(mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z);
            if (mesh->HasNormals())
                vertex.Normal = glm::vec3(mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z);
            else
                vertex.Normal = glm::vec3(0.0f, 1.0f, 0.0f);
            // Assimp ammette fino a 8 set di UV per vertice: usiamo solo il primo
            if (mesh->mTextureCoords[0])
                vertex.TexCoords = glm::vec2(mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y);
            else
                vertex.TexCoords = glm::vec2(0.0f, 0.0f);
            vertices.push_back(vertex);
        }

        // indici: ogni faccia (dopo Triangulate) è un triangolo di 3 indici
        for (unsigned int i = 0; i < mesh->mNumFaces; i++)
        {
            aiFace face = mesh->mFaces[i];
            for (unsigned int j = 0; j < face.mNumIndices; j++)
                indices.push_back(face.mIndices[j]);
        }

        // materiale -> texture diffuse (map_Kd) e speculari (map_Ks) del .mtl
        aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
        std::vector<Texture> diffuseMaps = loadMaterialTextures(material, aiTextureType_DIFFUSE, "texture_diffuse");
        textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());
        std::vector<Texture> specularMaps = loadMaterialTextures(material, aiTextureType_SPECULAR, "texture_specular");
        textures.insert(textures.end(), specularMaps.begin(), specularMaps.end());

        return Mesh(vertices, indices, textures);
    }

    // loadMaterialTextures: carica le texture di un certo tipo, riusando quelle già caricate
    std::vector<Texture> loadMaterialTextures(aiMaterial* mat, aiTextureType type, std::string typeName)
    {
        std::vector<Texture> textures;
        for (unsigned int i = 0; i < mat->GetTextureCount(type); i++)
        {
            aiString str;
            mat->GetTexture(type, i, &str);
            bool skip = false;
            for (unsigned int j = 0; j < textures_loaded.size(); j++)
            {
                if (std::strcmp(textures_loaded[j].path.data(), str.C_Str()) == 0)
                {
                    textures.push_back(textures_loaded[j]);
                    skip = true;
                    break;
                }
            }
            if (!skip)
            {
                Texture texture;
                texture.id = TextureFromFile(str.C_Str(), this->directory);
                texture.type = typeName;
                texture.path = str.C_Str();
                textures.push_back(texture);
                textures_loaded.push_back(texture);
            }
        }
        return textures;
    }
};

// TextureFromFile: carica un'immagine dalla cartella del modello e crea la texture OpenGL.
// inline: la funzione è definita in un header, così non si duplica se l'header è incluso più volte.
// NB: aiProcess_FlipUVs capovolge già le UV. Se altrove si usa stbi_set_flip_vertically_on_load(true)
// (come fa loadTexture in TowerDefense.cpp) le texture del modello risulterebbero capovolte due volte:
// qui lo disattiviamo esplicitamente prima di caricare.
inline unsigned int TextureFromFile(const char* path, const std::string& directory)
{
    std::string filename = directory + '/' + std::string(path);

    unsigned int textureID;
    glGenTextures(1, &textureID);

    int width, height, nrComponents;
    stbi_set_flip_vertically_on_load(false);
    unsigned char* data = stbi_load(filename.c_str(), &width, &height, &nrComponents, 0);
    if (data)
    {
        GLenum format = GL_RGB;
        if (nrComponents == 1)
            format = GL_RED;
        else if (nrComponents == 3)
            format = GL_RGB;
        else if (nrComponents == 4)
            format = GL_RGBA;

        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    else
    {
        std::cout << "Texture failed to load at path: " << filename << std::endl;
    }
    stbi_image_free(data);
    return textureID;
}
#endif
