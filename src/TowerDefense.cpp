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

// makeCell: quadrato unitario CENTRATO nell'origine, 2 triangoli (GL_TRIANGLES).
// Serve per disegnare qualsiasi cosa "piena" (nemici, torri, base, caselle colorate):
// si riusa lo stesso quad cambiando solo posizione, dimensione e colore.
std::vector<float> makeCell()
{
    return { -0.5f, -0.5f,   0.5f, -0.5f,   0.5f, 0.5f,
             -0.5f, -0.5f,   0.5f,  0.5f,  -0.5f, 0.5f };
}

// ---------------------------------------------------------------
// NEMICI. Tutto in "spazio griglia": 1 unità = 1 cella, origine in basso a sinistra.
// Il percorso è scritto in caselle (col, riga) e convertito nei centri delle caselle,
// così i nemici restano allineati alla griglia qualunque sia la sua dimensione sullo schermo.
// ---------------------------------------------------------------
struct Enemy {
    glm::vec2 position;   // posizione attuale (spazio griglia)
    int   waypointIndex;  // indice del prossimo waypoint da raggiungere
    float speed;          // celle al secondo
    bool  alive;          // false = arrivato alla fine (o morto): va ignorato
};

const int   TOTAL_ENEMIES  = 10;
const float SPAWN_INTERVAL = 1.5f;   // secondi tra due nemici
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 0.5f;   // lato del quadratino, in celle

std::vector<glm::vec2> waypoints;    // percorso fisso (almeno 2 punti)
std::vector<Enemy> enemies;          // tutti i nemici creati (anche quelli non più vivi)
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // parte già "pieno": il primo nemico nasce subito

// cellCenter: centro della casella (col, riga) in spazio griglia.
glm::vec2 cellCenter(int col, int row)
{
    return glm::vec2(col + 0.5f, row + 0.5f);
}

// spawnEnemy: crea un nemico sul primo waypoint, diretto al secondo.
void spawnEnemy()
{
    Enemy e;
    e.position = waypoints[0];
    e.waypointIndex = 1;
    e.speed = ENEMY_SPEED;
    e.alive = true;
    enemies.push_back(e);
    enemiesSpawned++;
}

// updateSpawner: cronometro basato su dt (secondi reali), non sui frame.
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer >= SPAWN_INTERVAL) {
        spawnTimer -= SPAWN_INTERVAL;
        spawnEnemy();
    }
}

// updateEnemies: sposta ogni nemico vivo verso il suo waypoint, senza superarlo.
void updateEnemies(float dt)
{
    for (Enemy& e : enemies) {
        if (!e.alive) continue;
        glm::vec2 dir = waypoints[e.waypointIndex] - e.position;
        float dist = glm::length(dir);
        float step = e.speed * dt;
        if (dist <= step) {
            e.position = waypoints[e.waypointIndex];   // arrivo esatto
            e.waypointIndex++;
            if (e.waypointIndex >= (int)waypoints.size())
                e.alive = false;                       // fine del percorso (qui: danno alla base)
        } else {
            e.position += (dir / dist) * step;
        }
    }
}

// drawQuad: disegna il quad unitario in una posizione (spazio griglia), con lato e colore dati.
// gridModel porta lo spazio griglia in pixel. Ordine: translate * scale (prima si scala, poi si sposta).
// Riutilizzabile da torri, base, caselle evidenziate.
void drawQuad(Shader& shader, unsigned int VAO, const glm::mat4& gridModel,
              glm::vec2 pos, float size, glm::vec3 color)
{
    glm::mat4 m = glm::translate(gridModel, glm::vec3(pos, 0.0f));
    m = glm::scale(m, glm::vec3(size, size, 1.0f));
    shader.setMat4("model", m);
    shader.setVec3("color", color);
    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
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
    // SHADER_DIR è definito in CMakeLists.txt (percorso assoluto): funziona da qualunque cartella
    Shader shader(SHADER_DIR "td.vs", SHADER_DIR "td.fs");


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

    // --- VAO/VBO del quad unitario (nemici e, in futuro, torri/base) ---
    unsigned int quadVAO, quadVBO;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    std::vector<float> quad = makeCell();
    glBufferData(GL_ARRAY_BUFFER, quad.size() * sizeof(float), quad.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // --- Percorso dei nemici, in caselle (col, riga) ---
    waypoints = { cellCenter(0, 6), cellCenter(9, 6), cellCenter(9, 1),
                  cellCenter(3, 1), cellCenter(3, 4), cellCenter(11, 4) };

    float lastTime = (float)glfwGetTime();

    while (!glfwWindowShouldClose(window))
    {
        // --- deltaTime: secondi dall'ultimo frame (limitato per evitare salti enormi) ---
        float now = (float)glfwGetTime();
        float dt = std::min(now - lastTime, 0.25f);
        lastTime = now;
        updateSpawner(dt);
        updateEnemies(dt);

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

        for (const Enemy& e : enemies)
        {
            if (!e.alive) continue;
            drawQuad(shader, quadVAO, model, e.position, ENEMY_SIZE, glm::vec3(1.0f, 0.3f, 0.3f));
        }
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
    glfwTerminate();
    return 0;
}