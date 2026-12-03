#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <iostream>
#include <vector>

#include "shader_s.h"

// ===============================================================
// COSTANTI
// ===============================================================
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN    = 40.0f;       // spazio libero attorno alla griglia (pixel del framebuffer)
const float MAX_DT    = 0.25f;       // dt massimo (s): evita salti enormi dopo un blocco della finestra

const int   TOTAL_ENEMIES  = 10;
const float SPAWN_INTERVAL = 1.5f;   // secondi tra due nemici
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 0.5f;   // lato del quadratino, in celle

// ===============================================================
// MESH: un VAO/VBO con i suoi vertici 2D (x, y) e la primitiva con cui disegnarli.
// La griglia (GL_LINES) e il quad pieno (GL_TRIANGLES) usano la stessa struttura.
// ===============================================================
struct Mesh {
    unsigned int VAO, VBO;
    GLsizei count;   // numero di vertici
    GLenum  mode;    // GL_LINES, GL_TRIANGLES, ...
};

// createMesh: copia i vertici sulla GPU (VBO) e descrive il loro formato (VAO).
// location 0 = aPos: 2 float per vertice.
Mesh createMesh(const std::vector<float>& vertices, GLenum mode)
{
    Mesh m;
    m.count = (GLsizei)(vertices.size() / 2);
    m.mode  = mode;
    glGenVertexArrays(1, &m.VAO);
    glGenBuffers(1, &m.VBO);
    glBindVertexArray(m.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    return m;
}

void deleteMesh(Mesh& m)
{
    glDeleteVertexArrays(1, &m.VAO);
    glDeleteBuffers(1, &m.VBO);
}

// drawMesh: disegna una mesh con la model matrix e il colore dati.
void drawMesh(Shader& shader, const Mesh& mesh, const glm::mat4& model, glm::vec3 color)
{
    shader.setMat4("model", model);
    shader.setVec3("color", color);
    glBindVertexArray(mesh.VAO);
    glDrawArrays(mesh.mode, 0, mesh.count);
}

// makeGrid: linee della griglia in "spazio griglia" (1 unità = 1 cella,
// origine in basso a sinistra). Ogni linea è una coppia di vertici (x, y).
std::vector<float> makeGrid(int rows, int cols)
{
    std::vector<float> v;
    for (int c = 0; c <= cols; ++c)   // cols+1 linee verticali
        v.insert(v.end(), { (float)c, 0.0f,  (float)c, (float)rows });
    for (int r = 0; r <= rows; ++r)   // rows+1 linee orizzontali
        v.insert(v.end(), { 0.0f, (float)r,  (float)cols, (float)r });
    return v;
}

// makeCell: quadrato unitario CENTRATO nell'origine (2 triangoli).
// Si riusa per tutto ciò che è "pieno" (nemici, torri, base, caselle colorate).
std::vector<float> makeCell()
{
    return { -0.5f, -0.5f,   0.5f, -0.5f,   0.5f, 0.5f,
             -0.5f, -0.5f,   0.5f,  0.5f,  -0.5f, 0.5f };
}

// makeGridModel: model matrix che porta lo spazio griglia nei pixel del framebuffer,
// centrando la griglia e lasciando MARGIN pixel attorno.
// translate * scale: sul vertice agisce prima la scala (celle -> pixel), poi lo spostamento.
// La sua inversa servirà per il picking (pixel del mouse -> cella).
glm::mat4 makeGridModel(int fbW, int fbH)
{
    float cell = std::min((fbW - 2.0f * MARGIN) / GRID_COLS,
                          (fbH - 2.0f * MARGIN) / GRID_ROWS);
    cell = std::max(cell, 1.0f);
    glm::vec2 origin((fbW - cell * GRID_COLS) * 0.5f,      // angolo in basso a sinistra
                     (fbH - cell * GRID_ROWS) * 0.5f);

    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(origin, 0.0f));
    return glm::scale(model, glm::vec3(cell, cell, 1.0f));
}

// drawQuad: quad unitario in posizione pos (spazio griglia), con lato size e colore dati.
void drawQuad(Shader& shader, const Mesh& quad, const glm::mat4& gridModel,
              glm::vec2 pos, float size, glm::vec3 color)
{
    glm::mat4 m = glm::translate(gridModel, glm::vec3(pos, 0.0f));
    m = glm::scale(m, glm::vec3(size, size, 1.0f));
    drawMesh(shader, quad, m, color);
}

// ===============================================================
// NEMICI. Tutto in spazio griglia. Il percorso è scritto in caselle (col, riga)
// e convertito nei centri delle caselle, così resta sempre allineato alla griglia.
// ===============================================================
struct Enemy {
    glm::vec2 position;   // posizione attuale (spazio griglia)
    int   waypointIndex;  // indice del prossimo waypoint da raggiungere
    float speed;          // celle al secondo
    bool  alive;          // false = da rimuovere (arrivato alla fine o, in futuro, ucciso)
};

// cellCenter: centro della casella (col, riga) in spazio griglia.
glm::vec2 cellCenter(int col, int row)
{
    return glm::vec2(col + 0.5f, row + 0.5f);
}

// Percorso fisso (almeno 2 punti): il primo è lo spawn, l'ultimo la base.
const std::vector<glm::vec2> waypoints = {
    cellCenter(0, 6), cellCenter(9, 6), cellCenter(9, 1),
    cellCenter(3, 1), cellCenter(3, 4), cellCenter(11, 4)
};

std::vector<Enemy> enemies;          // nemici vivi
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // parte già "pieno": il primo nemico nasce subito

// updateSpawner: cronometro basato su dt (secondi reali, non frame).
// Ogni SPAWN_INTERVAL crea un nemico sul primo waypoint, diretto al secondo.
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer < SPAWN_INTERVAL) return;
    spawnTimer -= SPAWN_INTERVAL;

    Enemy e;
    e.position = waypoints[0];
    e.waypointIndex = 1;
    e.speed = ENEMY_SPEED;
    e.alive = true;
    enemies.push_back(e);
    enemiesSpawned++;
}

// updateEnemies: sposta ogni nemico verso il suo waypoint senza superarlo;
// all'ultimo waypoint lo marca come non vivo.
void updateEnemies(float dt)
{
    for (Enemy& e : enemies) {
        glm::vec2 dir = waypoints[e.waypointIndex] - e.position;
        float dist = glm::length(dir);
        float step = e.speed * dt;
        if (dist > step) {
            e.position += (dir / dist) * step;
            continue;
        }
        e.position = waypoints[e.waypointIndex];   // arrivo esatto, niente overshoot
        e.waypointIndex++;
        if (e.waypointIndex >= (int)waypoints.size())
            e.alive = false;                       // fine percorso: qui andrà il danno alla base
    }
}

// removeDeadEnemies: elimina i nemici non vivi in un unico punto, DOPO gli update.
// Idioma erase-remove: remove_if sposta in fondo gli elementi da togliere, erase li cancella.
// Non si cancella dentro il for degli update perché erase invaliderebbe l'iterazione.
bool isDead(const Enemy& e) { return !e.alive; }

void removeDeadEnemies()
{
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), isDead), enemies.end());
}

// ===============================================================
// INPUT
// ===============================================================
void key_callback(GLFWwindow* w, int key, int scancode, int action, int mods)
{
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(w, true);
}

// ===============================================================
// MAIN
// ===============================================================
int main()
{
    // --- Finestra e contesto OpenGL 3.3 core ---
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

    // --- Shader e mesh ---
    // SHADER_DIR è definito in CMakeLists.txt (percorso assoluto): funziona da qualunque cartella
    Shader shader(SHADER_DIR "td.vs", SHADER_DIR "td.fs");
    Mesh gridMesh = createMesh(makeGrid(GRID_ROWS, GRID_COLS), GL_LINES);
    Mesh quadMesh = createMesh(makeCell(), GL_TRIANGLES);

    float lastTime = (float)glfwGetTime();

    while (!glfwWindowShouldClose(window))
    {
        // --- 1) Logica: avanza di dt secondi ---
        float now = (float)glfwGetTime();
        float dt = std::min(now - lastTime, MAX_DT);
        lastTime = now;

        updateSpawner(dt);
        updateEnemies(dt);
        removeDeadEnemies();

        // --- 2) Matrici del frame (su Retina il framebuffer è il doppio della finestra) ---
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbW == 0 || fbH == 0) { glfwWaitEvents(); continue; }  // finestra minimizzata
        glViewport(0, 0, fbW, fbH);  // NDC -> pixel: ultimo passo della trasformazione

        glm::mat4 gridModel  = makeGridModel(fbW, fbH);
        glm::mat4 projection = glm::ortho(0.0f, (float)fbW, 0.0f, (float)fbH);  // pixel -> NDC

        // --- 3) Disegno ---
        glClearColor(0.08f, 0.09f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        shader.use();
        shader.setMat4("projection", projection);

        drawMesh(shader, gridMesh, gridModel, glm::vec3(0.75f));
        for (const Enemy& e : enemies)
            drawQuad(shader, quadMesh, gridModel, e.position, ENEMY_SIZE, glm::vec3(1.0f, 0.3f, 0.3f));

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    deleteMesh(gridMesh);
    deleteMesh(quadMesh);
    glfwTerminate();
    return 0;
}
