#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "shader_s.h"

#include <algorithm>
#include <iostream>
#include <vector>

void processInput(GLFWwindow* window);
std::vector<float> makeGrid(int rows, int cols);
void updateSpawner(float dt);
void updateEnemies(float dt);

// settings
// Dimensioni della griglia: fissate a tempo di compilazione, non cambiano a runtime
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN = 40.0f;     // spazio libero attorno alla griglia (pixel del framebuffer)

// timing
float deltaTime = 0.0f;  // tempo tra il frame corrente e il precedente (secondi)
float lastFrame = 0.0f;

// ---------------------------------------------------------------
// NEMICI. Tutto in "spazio griglia": 1 unità = 1 cella, origine in basso a sinistra.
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

    // glfw: creazione finestra
    // ------------------------
    GLFWwindow* window = glfwCreateWindow(960, 640, "Tower Defense", NULL, NULL);
    if (window == NULL)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);

    // glad: carica tutti i puntatori alle funzioni OpenGL
    // ---------------------------------------------------
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // compila e linka lo shader program
    // ---------------------------------
    // SHADER_DIR è definito in CMakeLists.txt (percorso assoluto): funziona da qualunque cartella
    Shader ourShader(SHADER_DIR "td.vs", SHADER_DIR "td.fs");

    // griglia: vertici, VAO/VBO
    // -------------------------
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

        // --- Dimensione reale in pixel (su Retina è il doppio della finestra) ---
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);  // NDC -> pixel: ultimo passo della trasformazione

        // --- Lato della cella: la griglia deve stare tutta nello spazio disponibile ---
        float cell = std::min((fbW - 2.0f * MARGIN) / GRID_COLS,
                              (fbH - 2.0f * MARGIN) / GRID_ROWS);
        cell = std::max(cell, 1.0f);
        float gridW = cell * GRID_COLS;
        float gridH = cell * GRID_ROWS;
        glm::vec2 origin((fbW - gridW) * 0.5f, (fbH - gridH) * 0.5f);  // angolo in basso a sinistra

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

        // disegna i nemici: stesso quad, model diversa per ognuno
        ourShader.setVec3("color", glm::vec3(1.0f, 0.3f, 0.3f));
        glBindVertexArray(quadVAO);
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

        // glfw: scambia i buffer e gestisce gli eventi (tasti, mouse, ...)
        // -----------------------------------------------------------------
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // dealloca le risorse quando non servono più
    // ------------------------------------------
    glDeleteVertexArrays(1, &gridVAO);
    glDeleteBuffers(1, &gridVBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);

    // glfw: termina, liberando tutte le risorse GLFW
    // ----------------------------------------------
    glfwTerminate();
    return 0;
}

// processInput: chiede a GLFW se i tasti sono premuti in questo frame e reagisce
// -------------------------------------------------------------------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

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

// updateSpawner: cronometro basato su dt (secondi reali), non sui frame.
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
        e.alive = true;
        enemies.push_back(e);
        enemiesSpawned++;
    }
}

// updateEnemies: sposta ogni nemico vivo verso il suo waypoint, senza superarlo.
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
