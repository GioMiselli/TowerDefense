#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "shader_s.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

void processInput(GLFWwindow* window);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
std::vector<float> makeGrid(int rows, int cols);
void updateSpawner(float dt);
void updateEnemies(float dt);
void updateTowers(float dt);

// settings
// Dimensioni della griglia variabili 
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN = 40.0f;     // spazio libero attorno alla griglia 

// layout della griglia sullo schermo: calcolati a ogni frame nel render loop,
// globali perché servono anche alla mouse_button_callback per capire la cella cliccata
float cell = 1.0f;               // lato di una cella (pixel del framebuffer)
glm::vec2 origin(0.0f);          // angolo in basso a sinistra della griglia (pixel del framebuffer)

// timing
float deltaTime = 0.0f;  // tempo tra il frame corrente e il precedente (secondi)
float lastFrame = 0.0f;

// ---------------------------------------------------------------
// NEMICI 1 unità = 1 cella
// ---------------------------------------------------------------
struct Enemy {
    glm::vec2 position;   // posizione attuale (spazio griglia)
    int   waypointIndex;  // indice del prossimo waypoint da raggiungere
    float speed;          // celle al secondo
    int   hp;             // punti vita: a 0 il nemico è sconfitto
    bool  alive;          // false = arrivato alla fine o sconfitto
};

const int   TOTAL_ENEMIES  = 10;     //Numero di nemici da spawnare nel round
const float SPAWN_INTERVAL = 1.5f;   // tempo spawn tra due nemici
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 0.5f;   // lato del quadratino, in celle
const int   ENEMY_HP       = 3;      // vita iniziale di ogni nemico

// Percorso fisso, scritto come centri delle caselle (col + 0.5, riga + 0.5):
// così i nemici restano allineati alla griglia qualunque sia la sua dimensione sullo schermo.
// Il primo punto è lo spawn, l'ultimo la fine del percorso (almeno 2 punti).
std::vector<glm::vec2> waypoints = {
    glm::vec2(0.5f, 6.5f), glm::vec2(9.5f, 6.5f), glm::vec2(9.5f, 1.5f),
    glm::vec2(3.5f, 1.5f), glm::vec2(3.5f, 4.5f), glm::vec2(11.5f, 4.5f)
};
std::vector<Enemy> enemies;          // tutti i nemici creati (anche quelli non più vivi)
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // parte già "pieno": il primo nemico nasce subito

// ---------------------------------------------------------------
// TORRI: una per cella, si piazzano con click sinistro
// ---------------------------------------------------------------
struct Tower {
    int   col, row;       // cella occupata
    float cooldown;       // secondi che mancano al prossimo colpo (<= 0: pronta a colpire)
};

const int   TOWER_RANGE         = 1;     // raggio in celle: colpisce le celle intorno (area 3x3)
const int   TOWER_DAMAGE        = 1;     // vita tolta a ogni colpo
const float TOWER_FIRE_INTERVAL = 0.8f;  // secondi tra due colpi della stessa torre
const float TOWER_SIZE          = 0.6f;  // lato del quadratino, in celle

std::vector<Tower> towers;

int main()
{

// glfw: inizializzazione e configurazione
// ---------------------------------------
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

// glfw + glad 
// ------------------------
    GLFWwindow* window = glfwCreateWindow(960, 640, "Tower Defense", NULL, NULL);
    if (window == NULL)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetMouseButtonCallback(window, mouse_button_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

// SHADER_DIR PERCORSO SHADER
    Shader ourShader(SHADER_DIR "td.vs", SHADER_DIR "td.fs");

// griglia -> vertici, VAO/VBO
    std::vector<float> lines = makeGrid(GRID_ROWS, GRID_COLS);
    GLsizei gridVertexCount = (GLsizei)(lines.size() / 2);

    unsigned int gridVBO, gridVAO;
    glGenVertexArrays(1, &gridVAO);
    glGenBuffers(1, &gridVBO);
    glBindVertexArray(gridVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
    glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(float), lines.data(), GL_STATIC_DRAW);
    // location 0 = aPos: 2 float per vertice, stride 2 float.
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // quad unitario CENTRATO nell'origine, 2 triangoli: serve per disegnare
    // qualsiasi cosa "piena" (nemici, e in futuro torri, base, caselle colorate)
    // cambiando solo la model matrix e il colore.
    // ---------------------------------------------------------------------------
    float quadVertices[] = {
        -0.5f, -0.5f,   0.5f, -0.5f,   0.5f, 0.5f,
        -0.5f, -0.5f,   0.5f,  0.5f,  -0.5f, 0.5f
    };
    unsigned int quadVBO, quadVAO;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

// render loop
// -----------
    while (!glfwWindowShouldClose(window))
    {
        // logica per frame: tempo
        // -----------------------
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        // input e logica di gioco
        // -----------------------
        processInput(window);
        updateSpawner(deltaTime);
        updateEnemies(deltaTime);
        updateTowers(deltaTime);

        // --- Dimensione reale in pixel (su Retina è il doppio della finestra) ---
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);  // NDC -> pixel: ultimo passo della trasformazione

        // --- Lato della cella: la griglia deve stare tutta nello spazio disponibile ---
        cell = std::min((fbW - 2.0f * MARGIN) / GRID_COLS,
                              (fbH - 2.0f * MARGIN) / GRID_ROWS);
        cell = std::max(cell, 1.0f);
        float gridW = cell * GRID_COLS;
        float gridH = cell * GRID_ROWS;
        origin = glm::vec2((fbW - gridW) * 0.5f, (fbH - gridH) * 0.5f);  // angolo in basso a sinistra

        // render
        // ------
        glClearColor(0.08f, 0.09f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ourShader.use();

        // --- Projection ortografica: pixel [0,fbW]x[0,fbH] -> NDC [-1,1]x[-1,1] ---
        glm::mat4 projection = glm::ortho(0.0f, (float)fbW, 0.0f, (float)fbH);
        ourShader.setMat4("projection", projection);

        // --- Model della griglia: scrivi translate poi scale -> sul vertice agisce prima la scala ---
        // (porta lo spazio griglia, 1 unità = 1 cella, nei pixel del framebuffer)
        glm::mat4 gridModel = glm::mat4(1.0f);
        gridModel = glm::translate(gridModel, glm::vec3(origin, 0.0f));
        gridModel = glm::scale(gridModel, glm::vec3(cell, cell, 1.0f));

        // disegna la griglia
        ourShader.setMat4("model", gridModel);
        ourShader.setVec3("color", glm::vec3(0.75f));
        glBindVertexArray(gridVAO);
        glDrawArrays(GL_LINES, 0, gridVertexCount);

        // disegna le torri: stesso quad, centrato nella cella (col + 0.5, riga + 0.5)
        ourShader.setVec3("color", glm::vec3(0.2f, 0.4f, 1.0f));
        glBindVertexArray(quadVAO);
        for (const Tower& t : towers)
        {
            glm::mat4 model = gridModel;
            model = glm::translate(model, glm::vec3(t.col + 0.5f, t.row + 0.5f, 0.0f));
            model = glm::scale(model, glm::vec3(TOWER_SIZE, TOWER_SIZE, 1.0f));
            ourShader.setMat4("model", model);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        // disegna i nemici (dopo le torri, così passano sopra): model diversa per ognuno
        ourShader.setVec3("color", glm::vec3(1.0f, 0.3f, 0.3f));
        for (const Enemy& e : enemies)
        {
            if (!e.alive) continue;
            // si parte dalla model della griglia, così posizione e lato sono in celle
            glm::mat4 model = gridModel;
            model = glm::translate(model, glm::vec3(e.position, 0.0f));
            model = glm::scale(model, glm::vec3(ENEMY_SIZE, ENEMY_SIZE, 1.0f));
            ourShader.setMat4("model", model);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    glDeleteVertexArrays(1, &gridVAO);
    glDeleteBuffers(1, &gridVBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
    glfwTerminate();
    return 0;
}

// PER TASTI
// -------------------------------------------------------------------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

// mouse_button_callback: GLFW la chiama a ogni click.
// Click sinistro -> cella sotto il mouse -> piazza una torre se la cella è dentro la griglia e libera.
// È il percorso inverso del rendering: pixel -> spazio griglia (si annullano traslazione e scala della gridModel).
// -------------------------------------------------------------------------------
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;

    // il cursore è in "punti" della finestra (origine in alto a sinistra);
    // su Retina il framebuffer ha il doppio dei pixel, quindi si riscala
    double xpos, ypos;
    glfwGetCursorPos(window, &xpos, &ypos);
    int winW, winH, fbW, fbH;
    glfwGetWindowSize(window, &winW, &winH);
    glfwGetFramebufferSize(window, &fbW, &fbH);
    float px = (float)xpos * fbW / winW;
    float py = fbH - (float)ypos * fbH / winH;   // y verso l'alto, come nella projection

    // pixel -> spazio griglia: si toglie l'origine e si divide per il lato della cella
    int col = (int)std::floor((px - origin.x) / cell);
    int row = (int)std::floor((py - origin.y) / cell);
    if (col < 0 || col >= GRID_COLS || row < 0 || row >= GRID_ROWS) return;

    // una sola torre per cella
    for (const Tower& t : towers)
        if (t.col == col && t.row == row) return;

    Tower t;
    t.col = col;
    t.row = row;
    t.cooldown = 0.0f;   // pronta a colpire subito
    towers.push_back(t);
    std::cout << "Torre piazzata in (" << col << ", " << row << ")" << std::endl;
}

// makeGrid: crea i vertici della griglia in "spazio griglia" (1 unità = 1 cella,
// origine in basso a sinistra). Ogni linea e colonna è una coppia di vertici (x, y),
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

// updateSpawner: cronometro basato su dt 
// Ogni SPAWN_INTERVAL crea un nemico sul primo waypoint, diretto al secondo.
// ---------------------------------------------------------------------------
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer >= SPAWN_INTERVAL) {
        spawnTimer -= SPAWN_INTERVAL;
        Enemy e;
        e.position = waypoints[0];
        e.waypointIndex = 1;
        e.speed = ENEMY_SPEED;
        e.hp = ENEMY_HP;
        e.alive = true;
        enemies.push_back(e);
        enemiesSpawned++;
    }
}

// updateEnemies: sposta ogni nemico vivo verso il suo waypoint
// ------------------------------------------------------------------------------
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

// updateTowers: ogni torre, quando il cooldown è scaduto, colpisce il primo nemico
// vivo che si trova nella sua area (TOWER_RANGE celle intorno), poi riparte il cooldown.
// L'area è un quadrato di caselle: il nemico è a tiro se la sua cella dista al massimo
// TOWER_RANGE sia in colonna sia in riga (distanza di Chebyshev), non un cerchio.
// Se nessun nemico è a tiro il cooldown resta scaduto: la torre colpisce appena qualcuno entra.
// ------------------------------------------------------------------------------
void updateTowers(float dt)
{
    for (Tower& t : towers) {
        t.cooldown -= dt;
        if (t.cooldown > 0.0f) continue;
        for (Enemy& e : enemies) {
            if (!e.alive) continue;
            int col = (int)std::floor(e.position.x);   // cella in cui si trova il nemico
            int row = (int)std::floor(e.position.y);
            if (std::abs(col - t.col) <= TOWER_RANGE && std::abs(row - t.row) <= TOWER_RANGE) {
                e.hp -= TOWER_DAMAGE;
                if (e.hp <= 0)
                    e.alive = false;                    // sconfitto
                t.cooldown = TOWER_FIRE_INTERVAL;
                break;                                  // un colpo alla volta
            }
        }
    }
}
