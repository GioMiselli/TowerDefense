#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <iostream>
#include <vector>

#include "shader_s.h"

// Dimensioni della griglia: fissate a tempo di compilazione, non cambiano a runtime
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN = 40.0f;     // spazio libero attorno alla griglia (pixel del framebuffer)

// ---------------------------------------------------------------
// makeGrid: crea i vertici della griglia in "spazio griglia" (1 unità = 1 cella,
// origine in basso a sinistra). Ogni linea è una coppia di vertici (x, y),
// da disegnare con GL_LINES.
// ---------------------------------------------------------------
std::vector<float> makeGrid(int rows, int cols)
{
    std::vector<float> v;
    for (int c = 0; c <= cols; ++c)   // cols+1 linee verticali
        v.insert(v.end(), { (float)c, 0.0f,  (float)c, (float)rows });
    for (int r = 0; r <= rows; ++r)   // rows+1 linee orizzontali
        v.insert(v.end(), { 0.0f, (float)r,  (float)cols, (float)r });
    return v;
}

void key_callback(GLFWwindow* w, int key, int scancode, int action, int mods)
{
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(w, true);
}

int main()
{

// --- glfw creazione finestra-------------------------------------------------
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    GLFWwindow* window = glfwCreateWindow(960, 640, "Tower Defense", NULL, NULL);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }
//---------------------------------------------------------

// --- Percorsi shader ---
    Shader shader("shaders/td.vs", "shaders/td.fs");


// --- VAO/VBO ---
    unsigned int VAO, VBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);

// QUI INSERIRE I PARAMETRI NUMERO DI RGHE E DI COLONNE PER COSTRUIRE LA GRIGLI DI GIOCO
    std::vector<float> lines = makeGrid(GRID_ROWS, GRID_COLS);

    glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(float), lines.data(), GL_STATIC_DRAW);
    GLsizei vertexCount = (GLsizei)(lines.size() / 2);
    // location 0 = aPos: 2 float per vertice, stride 2 float.
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    while (!glfwWindowShouldClose(window))
    {
        // --- Dimensione reale in pixel (su Retina è il doppio della finestra) ---
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbW == 0 || fbH == 0) { glfwWaitEvents(); continue; }  // finestra minimizzata
        glViewport(0, 0, fbW, fbH);  // NDC -> pixel: ultimo passo della trasformazione

        // --- Lato della cella: la griglia deve stare tutta nello spazio disponibile ---
        float cell = std::min((fbW - 2.0f * MARGIN) / GRID_COLS,
                              (fbH - 2.0f * MARGIN) / GRID_ROWS);
        cell = std::max(cell, 1.0f);
        float gridW = cell * GRID_COLS;
        float gridH = cell * GRID_ROWS;
        glm::vec2 origin((fbW - gridW) * 0.5f, (fbH - gridH) * 0.5f);  // angolo in basso a sinistra

        // --- Model: scrivi translate poi scale -> sul vertice agisce prima la scala ---
        glm::mat4 model(1.0f);
        model = glm::translate(model, glm::vec3(origin, 0.0f));
        model = glm::scale(model, glm::vec3(cell, cell, 1.0f));

        // --- Projection ortografica: pixel [0,fbW]x[0,fbH] -> NDC [-1,1]x[-1,1] ---
        glm::mat4 projection = glm::ortho(0.0f, (float)fbW, 0.0f, (float)fbH);

        // --- Disegno ---
        glClearColor(0.08f, 0.09f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        shader.use();
        shader.setMat4("model", model);
        shader.setMat4("projection", projection);
        shader.setVec3("color", glm::vec3(0.75f));

        glBindVertexArray(VAO);
        glDrawArrays(GL_LINES, 0, vertexCount);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glfwTerminate();
    return 0;
}