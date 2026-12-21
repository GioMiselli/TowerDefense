// Tower Defense 3D - progetto per il corso di Computer Graphics.
//
// Parti riprese dagli esempi del corso:
// - main, finestra GLFW, GLAD, render loop, deltaTime, processInput,
//   framebuffer_size_callback, VAO/VBO, luce e materiale:          Examples/Example 23/Main.cpp
// - classi Shader (shader_s.h), Model e Mesh (model.h, mesh.h):     Example 23 e demos (slide LAB 9.2)
// - caricamento e disegno dei modelli:                              demos/Loader/Main.cpp
// - blending e HUD con glm::ortho in pixel:                         demos/Text_Rendering/Main.cpp
// - stato della partita con enum GameState:                         demos/Simple_Game/Main.cpp
// - toon shading in model.fs:                                       Phong di Example 23 + lezione L07
// - click -> cella (screenToCell):                                  ray casting visto a lezione
// - suoni con irrKlang:                                             demos/Sounds/Main.cpp
// Il resto (logica di gioco, animazioni, font, camera sui 4 lati) è nostro.
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "shader_s.h"
#include "model.h"
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// USE_SOUND è definito dal CMakeLists solo su Windows, dove irrKlang è collegato
#ifdef USE_SOUND
#include <irrKlang.h>
irrklang::ISoundEngine* soundEngine = NULL;
#endif

// griglia
const int GRID_ROWS = 8;
const int GRID_COLS = 12;

// HUD: il testo è disegnato a quadratini (vedi FONT). Un "pixel" del font è alto fbHeight / 180,
// così le scritte scalano con la finestra.
const float HUD_MARGIN       = 40.0f;   // distanza delle scritte dal bordo, in pixel
const float HUD_PIXEL_RATIO  = 1.0f / 180.0f;
const float BANNER_SCALE     = 2.5f;    // scritte al centro rispetto al contatore
const float HELP_SCALE       = 0.7f;    // comandi in basso rispetto al contatore
const float WAVE_BANNER_TIME = 2.0f;    // secondi di "INIZIO ONDATA" prima che partano i nemici
const int   GLYPH_W          = 5;
const int   GLYPH_H          = 7;
const int   GLYPH_ADVANCE    = 6;       // 5 colonne + 1 di spazio

// camera: ferma, guarda il centro della griglia da uno dei 4 lati.
// Mondo: y verso l'alto, griglia sul pavimento y = 0, 1 unità = 1 cella.
// La cella (col, riga) occupa x in [col, col+1] e z in [-(riga+1), -riga].
const float CAMERA_FOV_DEG       = 45.0f;
const float CAMERA_PITCH_DEG     = 45.0f;   // 90 = dritta dall'alto
const float CAMERA_DISTANCE      = 14.5f;   // vista da davanti o da dietro
const float CAMERA_DISTANCE_SIDE = 16.5f;   // vista dai lati: la griglia è più lunga che larga
// la luce gira insieme alla camera, così i modelli sono sempre illuminati dal lato di chi guarda
const glm::vec3 LIGHT_OFFSET(-6.0f, 8.0f, 6.0f);

int cameraSide = 0;   // 0 = davanti, 1 = destra, 2 = dietro, 3 = sinistra

// globali perché servono anche a screenToCell
glm::mat4 view       = glm::mat4(1.0f);
glm::mat4 projection = glm::mat4(1.0f);

// timing
float deltaTime = 0.0f;
float lastFrame = 0.0f;

// nemici
// ------
struct Enemy {
    glm::vec2 position;    // in spazio griglia
    int   nextWaypoint;
    int   hp;
    bool  alive;           // false = arrivato in fondo o sconfitto
    float deathTimer;      // > 0 mentre cade dopo essere stato sconfitto
};

const int   TOTAL_ENEMIES  = 50;
const float SPAWN_INTERVAL = 1.5f;   // secondi
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 0.95f;  // lato del cappello visto dall'alto, in celle
const int   ENEMY_HP       = 3;

// Fungo esportato da Blender. Ingombro nel .obj: x in [-1.32, 0.81], y in [0, 1.87], z in [-1.08, 1.09].
// Il cappello è largo circa 2.17: lo scaliamo di ENEMY_SIZE / 2.17 e lo centriamo nella cella.
const float ENEMY_MODEL_SIZE     = 2.17f;
const float ENEMY_MODEL_CENTER_X = -0.255f;
const float ENEMY_MODEL_CENTER_Z = 0.005f;

// sconfitta: il fungo cade di lato a scatti, resta un attimo a terra e sparisce
const float ENEMY_FALL_TIME   = 0.4f;
const int   ENEMY_FALL_POSES  = 4;      // 22.5°, 45°, 67.5°, 90°
const float ENEMY_GROUND_TIME = 0.4f;
const float ENEMY_DEATH_TIME  = ENEMY_FALL_TIME + ENEMY_GROUND_TIME;

// Percorso: centri delle celle (col + 0.5, riga + 0.5), il primo punto è lo spawn.
// Per ora una linea dritta sulla riga centrale.
const int PATH_ROW = GRID_ROWS / 2;
std::vector<glm::vec2> waypoints = {
    glm::vec2(0.5f,             PATH_ROW + 0.5f),
    glm::vec2(GRID_COLS - 0.5f, PATH_ROW + 0.5f)
};
std::vector<glm::vec2> pathCells;    // riempito da buildPathCells
std::vector<Enemy> enemies;          // anche quelli non più vivi
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // il primo nemico nasce subito

// stato della partita
// -------------------
enum GameState { PLAYING, VICTORY, DEFEAT };
GameState gameState = PLAYING;

const int BASE_LIVES = 10;
int   lives = BASE_LIVES;
float waveBannerTimer = WAVE_BANNER_TIME;

// monete: 1 al secondo, una rana costa 5
// --------------------------------------
const int   START_COINS        = 10;
const int   COINS_PER_TICK     = 1;
const float COIN_TICK_INTERVAL = 1.0f;
const int   TOWER_COST         = 5;
int   coins     = START_COINS;
float coinTimer = 0.0f;

// torri (rane)
// ------------
struct Tower {
    int   col, row;
    int   rotation;      // quarti di giro, 0 = guarda avanti
    float cooldown;      // <= 0: pronta a colpire
    float flashTimer;    // > 0: il range lampeggia
    float flipTimer;     // > 0: sta facendo il backflip
};

const int   TOWER_RANGE         = 2;     // celle colpite davanti alla rana
const int   TOWER_DAMAGE        = 1;
const float TOWER_FIRE_INTERVAL = 1.5f;
const float TOWER_FLASH_TIME    = 0.15f;
const float TOWER_FLIP_TIME     = 0.5f;
const int   TOWER_FLIP_POSES    = 4;     // 72°, 144°, 216°, 288°
const float TOWER_SIZE          = 1.0f;  // lato più lungo visto dall'alto, in celle

// Rana esportata da Blender. Ingombro nel .obj: x in [-1.34, 1.34], y in [-0.16, 2.07], z in [-2.29, 1.02].
// Dall'alto il lato più lungo è z (~3.3), centrato in z = -0.635.
const float TOWER_MODEL_SIZE     = 3.3f;
const float TOWER_MODEL_CENTER_Z = -0.635f;
const float TOWER_MODEL_CENTER_Y = 0.5f;    // perno del backflip
const float TOWER_MODEL_BOTTOM_Y = -0.16f;  // piedi

std::vector<Tower> towers;
int previewRotation = 0;   // rotazione della rana in anteprima, cambia con R

const float PREVIEW_ALPHA = 0.5f;
const float RANGE_ALPHA   = 0.35f;
const float BANNER_ALPHA  = 0.6f;

const glm::vec3 FROG_COLOR(0.3f, 0.75f, 0.3f);
const glm::vec3 ENEMY_COLOR(0.9f, 0.1f, 0.1f);

void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void processInput(GLFWwindow* window);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);
bool canPlaceTower(int col, int row);
glm::vec3 gridToWorld(glm::vec2 gridPos);
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle);
glm::mat4 enemyModelMatrix(glm::vec2 position, float fallAngle);
float towerFlipAngle(const Tower& tower);
float enemyFallAngle(const Enemy& enemy);
glm::ivec2 towerDirection(int rotation);
bool inTowerRange(const Tower& tower, int col, int row);
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation);
std::vector<float> buildGridLines(int rows, int cols);
void buildPathCells();
bool screenToCell(GLFWwindow* window, int& col, int& row);
void drawQuad(Shader& shader, const glm::mat4& baseModel, glm::vec2 center);
void updateSpawner(float dt);
void updateEnemies(float dt);
void updateTowers(float dt);
void updateCoins(float dt);
int  enemiesRemaining();
bool anyEnemyFalling();
void updateGameState();
float textWidth(const std::string& text, float pixel);
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color);
void drawBanner(Shader& shader, const std::string& text, int fbWidth, int fbHeight, float pixel, glm::vec3 color);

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

    // glfw: creazione della finestra
    // ------------------------------
    GLFWwindow* window = glfwCreateWindow(960, 640, "Tower Defense", NULL, NULL);
    if (window == NULL)
    {
        std::cout << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetKeyCallback(window, key_callback);

    // glad: carica i puntatori alle funzioni OpenGL
    // ---------------------------------------------
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

#ifdef USE_SOUND
    soundEngine = irrklang::createIrrKlangDevice();
    if (!soundEngine)
        std::cout << "Failed to initialize irrKlang, niente suoni" << std::endl;
    else
        // preload: il primo play2D non deve aspettare il disco
        soundEngine->addSoundSourceFromFile(MEDIA_DIR "crah.wav", irrklang::ESM_AUTO_DETECT, true);
#endif

    // trasparenza per range, anteprima e fascia del banner
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // shader a colore pieno per griglia, percorso, range e testo
    Shader flatShader(SHADER_DIR "td.vs", SHADER_DIR "td.fs");

    // griglia
    std::vector<float> gridVertices = buildGridLines(GRID_ROWS, GRID_COLS);
    GLsizei gridVertexCount = (GLsizei)(gridVertices.size() / 2);

    unsigned int gridVBO, gridVAO;
    glGenVertexArrays(1, &gridVAO);
    glGenBuffers(1, &gridVBO);
    glBindVertexArray(gridVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
    glBufferData(GL_ARRAY_BUFFER, gridVertices.size() * sizeof(float), gridVertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // quad di lato 1 centrato nell'origine: con model matrix e colore diversi
    // diventa una cella del percorso, una casella del range o un pixel del font
    float quadVertices[] = {
        -0.5f, -0.5f,
         0.5f, -0.5f,
         0.5f,  0.5f,
        -0.5f, -0.5f,
         0.5f,  0.5f,
        -0.5f,  0.5f
    };
    unsigned int quadVBO, quadVAO;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // modelli 3D
    Shader modelShader(SHADER_DIR "model.vs", SHADER_DIR "model.fs");
    Model towerModel(RESOURCES_DIR "Rana+Cappello.obj");
    Model enemyModel(RESOURCES_DIR "Mushroom.obj");

    // uniform che non cambiano mai. La luce è fissa (valori della slide 9.1): se cambiasse
    // colore come in Example 23 le fasce del toon non si leggerebbero più.
    modelShader.use();
    modelShader.setVec3("light.ambient", 0.2f, 0.2f, 0.2f);
    modelShader.setVec3("light.diffuse", 0.5f, 0.5f, 0.5f);
    modelShader.setVec3("light.specular", 1.0f, 1.0f, 1.0f);
    modelShader.setVec3("material.specular", 0.5f, 0.5f, 0.5f);
    modelShader.setFloat("material.shininess", 32.0f);

    buildPathCells();

    // senza questa riga il primo deltaTime conterebbe anche il caricamento dei modelli
    lastFrame = static_cast<float>(glfwGetTime());

    // render loop
    // -----------
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastFrame;
        lastFrame = currentFrame;

        processInput(window);

        // a partita finita la scena resta ferma ma si continua a disegnarla
        if (gameState == PLAYING)
        {
            // lo spawner aspetta che sparisca "INIZIO ONDATA"
            waveBannerTimer -= deltaTime;
            if (waveBannerTimer <= 0.0f)
                updateSpawner(deltaTime);
            updateEnemies(deltaTime);
            updateTowers(deltaTime);
            updateCoins(deltaTime);
            updateGameState();
        }

        // dimensione in pixel del framebuffer (su Retina è il doppio della finestra)
        int fbWidth, fbHeight;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        if (fbHeight == 0) fbHeight = 1;   // finestra ridotta a icona
        float hudPixel = fbHeight * HUD_PIXEL_RATIO;

        glClearColor(0.08f, 0.09f, 0.11f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // camera: la posizione "da davanti" viene girata di cameraSide quarti di giro
        // attorno all'asse verticale che passa per il centro della griglia
        glm::vec3 gridCenter = gridToWorld(glm::vec2(GRID_COLS * 0.5f, GRID_ROWS * 0.5f));
        float distance = CAMERA_DISTANCE;
        if (cameraSide == 1 || cameraSide == 3)
            distance = CAMERA_DISTANCE_SIDE;
        float pitch = glm::radians(CAMERA_PITCH_DEG);
        glm::vec3 frontOffset = distance * glm::vec3(0.0f, sin(pitch), cos(pitch));
        glm::mat4 sideRotation = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f * cameraSide), glm::vec3(0.0f, 1.0f, 0.0f));
        // w = 0: sono direzioni, non punti
        glm::vec3 cameraPos = gridCenter + glm::vec3(sideRotation * glm::vec4(frontOffset, 0.0f));
        glm::vec3 lightPos  = gridCenter + glm::vec3(sideRotation * glm::vec4(LIGHT_OFFSET, 0.0f));
        view = glm::lookAt(cameraPos, gridCenter, glm::vec3(0.0f, 1.0f, 0.0f));
        projection = glm::perspective(glm::radians(CAMERA_FOV_DEG), (float)fbWidth / (float)fbHeight, 0.1f, 100.0f);

        flatShader.use();
        flatShader.setFloat("alpha", 1.0f);
        flatShader.setMat4("projection", projection);
        flatShader.setMat4("view", view);

        // spazio griglia (x = colonna, y = riga) -> pavimento: rotazione di -90° attorno a X
        glm::mat4 gridModel = glm::mat4(1.0f);
        gridModel = glm::rotate(gridModel, glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

        // percorso, prima della griglia così le linee restano sopra
        glBindVertexArray(quadVAO);
        flatShader.setVec3("color", glm::vec3(0.8f, 0.7f, 0.55f));
        for (const glm::vec2& cell : pathCells)
            drawQuad(flatShader, gridModel, cell);

        // range: lampeggia sulle torri che hanno appena colpito
        flatShader.setVec3("color", glm::vec3(1.0f, 0.4f, 0.7f));
        flatShader.setFloat("alpha", RANGE_ALPHA);
        for (const Tower& tower : towers)
            if (tower.flashTimer > 0.0f)
                drawTowerRange(flatShader, gridModel, tower.col, tower.row, tower.rotation);

        // anteprima solo dove il click piazzerebbe davvero una rana
        int hoverCol, hoverRow;
        bool showPreview = false;
        if (screenToCell(window, hoverCol, hoverRow))
            showPreview = canPlaceTower(hoverCol, hoverRow);
        if (showPreview)
            drawTowerRange(flatShader, gridModel, hoverCol, hoverRow, previewRotation);
        flatShader.setFloat("alpha", 1.0f);

        // griglia
        flatShader.setVec3("color", glm::vec3(0.75f));
        flatShader.setMat4("model", gridModel);
        glBindVertexArray(gridVAO);
        glDrawArrays(GL_LINES, 0, gridVertexCount);

        // Depth test solo per i modelli 3D: il pavimento è già disegnato e così
        // le linee della griglia non sfarfallano con le celle del percorso.
        glEnable(GL_DEPTH_TEST);
        modelShader.use();
        modelShader.setMat4("projection", projection);
        modelShader.setMat4("view", view);
        modelShader.setVec3("light.position", lightPos);
        modelShader.setVec3("viewPos", cameraPos);
        modelShader.setFloat("alpha", 1.0f);

        // rane
        modelShader.setVec3("material.ambient", FROG_COLOR);
        modelShader.setVec3("material.diffuse", FROG_COLOR);
        for (const Tower& tower : towers)
        {
            modelShader.setMat4("model", towerModelMatrix(tower.col, tower.row, tower.rotation, towerFlipAngle(tower)));
            towerModel.Draw(modelShader);
        }

        // funghi, vivi o ancora in caduta
        modelShader.setVec3("material.ambient", ENEMY_COLOR);
        modelShader.setVec3("material.diffuse", ENEMY_COLOR);
        for (const Enemy& enemy : enemies)
        {
            if (!enemy.alive && enemy.deathTimer <= 0.0f) continue;
            modelShader.setMat4("model", enemyModelMatrix(enemy.position, enemyFallAngle(enemy)));
            enemyModel.Draw(modelShader);
        }

        // La rana in anteprima è semitrasparente, quindi va disegnata per ultima:
        // il blending si mescola con quello che c'è già nel framebuffer.
        if (showPreview)
        {
            modelShader.setVec3("material.ambient", FROG_COLOR);
            modelShader.setVec3("material.diffuse", FROG_COLOR);
            modelShader.setFloat("alpha", PREVIEW_ALPHA);
            modelShader.setMat4("model", towerModelMatrix(hoverCol, hoverRow, previewRotation, 0.0f));
            towerModel.Draw(modelShader);
        }
        glDisable(GL_DEPTH_TEST);

        // HUD: proiezione ortografica in pixel e niente camera, le scritte restano attaccate allo schermo
        flatShader.use();
        flatShader.setMat4("projection", glm::ortho(0.0f, (float)fbWidth, 0.0f, (float)fbHeight));
        flatShader.setMat4("view", glm::mat4(1.0f));
        glBindVertexArray(quadVAO);

        // riga in alto: vite a sinistra, monete al centro, nemici a destra
        float topY = fbHeight - (2.0f + GLYPH_H) * hudPixel;

        std::string livesText = "VITE: " + std::to_string(lives);
        drawText(flatShader, livesText, glm::vec2(HUD_MARGIN, topY), hudPixel, glm::vec3(1.0f));

        // gialle se bastano per una rana, grigie se no
        std::string coinsText = "MONETE: " + std::to_string(coins);
        glm::vec2 coinsPos(fbWidth * 0.5f - textWidth(coinsText, hudPixel) * 0.5f, topY);
        glm::vec3 coinsColor = glm::vec3(0.6f);
        if (coins >= TOWER_COST) coinsColor = glm::vec3(1.0f, 0.85f, 0.2f);
        drawText(flatShader, coinsText, coinsPos, hudPixel, coinsColor);

        std::string enemiesText = "NEMICI: " + std::to_string(enemiesRemaining());
        glm::vec2 enemiesPos(fbWidth - HUD_MARGIN - textWidth(enemiesText, hudPixel), topY);
        drawText(flatShader, enemiesText, enemiesPos, hudPixel, glm::vec3(1.0f));

        // comandi in basso, più piccoli e grigi
        float helpPixel = hudPixel * HELP_SCALE;
        float bottomY = 2.0f * helpPixel;
        glm::vec3 helpColor = glm::vec3(0.7f);
        std::string cameraHelp = "A/D: RUOTA GRIGLIA";
        std::string rotateHelp = "R: RUOTA RANA";
        std::string placeHelp  = "CLICK: PIAZZA";
        drawText(flatShader, cameraHelp, glm::vec2(HUD_MARGIN, bottomY), helpPixel, helpColor);
        drawText(flatShader, rotateHelp, glm::vec2(fbWidth * 0.5f - textWidth(rotateHelp, helpPixel) * 0.5f, bottomY), helpPixel, helpColor);
        drawText(flatShader, placeHelp,  glm::vec2(fbWidth - HUD_MARGIN - textWidth(placeHelp, helpPixel), bottomY), helpPixel, helpColor);

        // scritta al centro, una alla volta
        float bannerPixel = hudPixel * BANNER_SCALE;
        if (gameState == VICTORY)
            drawBanner(flatShader, "VITTORIA", fbWidth, fbHeight, bannerPixel, glm::vec3(0.3f, 1.0f, 0.4f));
        else if (gameState == DEFEAT)
            drawBanner(flatShader, "SCONFITTA", fbWidth, fbHeight, bannerPixel, glm::vec3(1.0f, 0.3f, 0.3f));
        else if (waveBannerTimer > 0.0f)
            drawBanner(flatShader, "INIZIO ONDATA", fbWidth, fbHeight, bannerPixel, glm::vec3(1.0f, 0.85f, 0.2f));

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &gridVAO);
    glDeleteBuffers(1, &gridVBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
#ifdef USE_SOUND
    if (soundEngine) soundEngine->drop();
#endif
    glfwTerminate();
    return 0;
}

// glfw: quando la finestra cambia dimensione viene chiamata questa funzione
// -------------------------------------------------------------------------
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
}

// Esc chiude la finestra
// ----------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

// click sinistro: piazza una rana nella cella sotto il mouse
// ----------------------------------------------------------
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;

    int col, row;
    if (!screenToCell(window, col, row)) return;
    if (!canPlaceTower(col, row)) return;

    coins -= TOWER_COST;

    Tower newTower;
    newTower.col = col;
    newTower.row = row;
    newTower.rotation = previewRotation;
    newTower.cooldown = 0.0f;
    newTower.flashTimer = 0.0f;
    newTower.flipTimer = TOWER_FLIP_TIME;   // appena piazzata fa un backflip
    towers.push_back(newTower);

#ifdef USE_SOUND
    if (soundEngine) soundEngine->play2D(MEDIA_DIR "crah.wav");
#endif
}

// Qui arriva un evento per ogni pressione, mentre glfwGetKey in processInput dice solo se il tasto
// è giù in questo frame: tenendo premuto R la rana gira una volta sola.
// R ruota la rana in anteprima, A e D spostano la camera sul lato a sinistra o a destra.
// -----------------------------------------------------------------------------
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action != GLFW_PRESS) return;

    if (key == GLFW_KEY_R)
        previewRotation = (previewRotation + 1) % 4;
    if (key == GLFW_KEY_D)
        cameraSide = (cameraSide + 1) % 4;
    if (key == GLFW_KEY_A)
        cameraSide = (cameraSide + 3) % 4;   // +3 equivale a -1 senza andare sotto zero
}

// una rana si può piazzare a partita in corso, con abbastanza monete, fuori dal percorso
// e su una cella libera. La usano sia il click sia l'anteprima.
// -----------------------------------------------------------------------------
bool canPlaceTower(int col, int row)
{
    if (gameState != PLAYING) return false;
    if (coins < TOWER_COST) return false;

    for (const glm::vec2& cell : pathCells)
        if ((int)std::floor(cell.x) == col && (int)std::floor(cell.y) == row) return false;

    for (const Tower& tower : towers)
        if (tower.col == col && tower.row == row) return false;

    return true;
}

// direzione in cui guarda la rana. Con rotation = 0 il cappello punta verso le righe
// crescenti (in alto sullo schermo), poi si gira in senso orario.
// -----------------------------------------------------------------------------
glm::ivec2 towerDirection(int rotation)
{
    const glm::ivec2 directions[4] = {
        glm::ivec2( 0,  1),   // su
        glm::ivec2( 1,  0),   // destra
        glm::ivec2( 0, -1),   // giù
        glm::ivec2(-1,  0)    // sinistra
    };
    return directions[rotation];
}

// il range sono le TOWER_RANGE celle in fila davanti alla rana
// ------------------------------------------------------------
bool inTowerRange(const Tower& tower, int col, int row)
{
    glm::ivec2 dir = towerDirection(tower.rotation);
    for (int k = 1; k <= TOWER_RANGE; k++)
        if (col == tower.col + dir.x * k && row == tower.row + dir.y * k)
            return true;
    return false;
}

// colora le celle del range che stanno dentro la griglia.
// quadVAO, colore e alpha li imposta chi chiama.
// -----------------------------------------------------------------------------
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation)
{
    glm::ivec2 dir = towerDirection(rotation);
    for (int k = 1; k <= TOWER_RANGE; k++) {
        int rangeCol = col + dir.x * k;
        int rangeRow = row + dir.y * k;
        if (rangeCol < 0 || rangeCol >= GRID_COLS || rangeRow < 0 || rangeRow >= GRID_ROWS) continue;
        drawQuad(shader, gridModel, glm::vec2(rangeCol + 0.5f, rangeRow + 0.5f));
    }
}

// stessa trasformazione di gridModel, per un punto solo: (x, y) -> (x, 0, -y)
// ---------------------------------------------------------------------------
glm::vec3 gridToWorld(glm::vec2 gridPos)
{
    return glm::vec3(gridPos.x, 0.0f, -gridPos.y);
}

// model matrix della rana nella cella (col, row), girata di rotation quarti di giro
// e ribaltata all'indietro di flipAngle gradi durante il backflip
// -----------------------------------------------------------------------------
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle)
{
    // da leggere dal basso: centra l'impronta, backflip attorno al centro del corpo,
    // rotazione attorno a Y, piedi a terra, scala in celle, spostamento nella cella
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, gridToWorld(glm::vec2(col + 0.5f, row + 0.5f)));
    model = glm::scale(model, glm::vec3(TOWER_SIZE / TOWER_MODEL_SIZE));
    model = glm::translate(model, glm::vec3(0.0f, -TOWER_MODEL_BOTTOM_Y, 0.0f));
    model = glm::rotate(model, glm::radians(-90.0f * rotation), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::translate(model, glm::vec3(0.0f, TOWER_MODEL_CENTER_Y, 0.0f));
    model = glm::rotate(model, glm::radians(flipAngle), glm::vec3(1.0f, 0.0f, 0.0f));
    model = glm::translate(model, glm::vec3(0.0f, -TOWER_MODEL_CENTER_Y, 0.0f));
    model = glm::translate(model, glm::vec3(0.0f, 0.0f, -TOWER_MODEL_CENTER_Z));
    return model;
}

// model matrix del fungo: si muove in modo continuo, quindi prende la posizione e non la cella
// -----------------------------------------------------------------------------
glm::mat4 enemyModelMatrix(glm::vec2 position, float fallAngle)
{
    // da leggere dal basso: caduta attorno al piede (verso -x), centratura, scala, spostamento
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, gridToWorld(position));
    model = glm::scale(model, glm::vec3(ENEMY_SIZE / ENEMY_MODEL_SIZE));
    model = glm::translate(model, glm::vec3(-ENEMY_MODEL_CENTER_X, 0.0f, -ENEMY_MODEL_CENTER_Z));
    model = glm::rotate(model, glm::radians(fallAngle), glm::vec3(0.0f, 0.0f, 1.0f));
    return model;
}

// Il backflip è fatto di pose fisse e non di una rotazione continua:
// il giro è diviso in TOWER_FLIP_POSES + 1 parti e si mostra una posa alla volta.
// -----------------------------------------------------------------------------
float towerFlipAngle(const Tower& tower)
{
    if (tower.flipTimer <= 0.0f) return 0.0f;
    float progress = 1.0f - tower.flipTimer / TOWER_FLIP_TIME;
    int pose = (int)(progress * TOWER_FLIP_POSES) + 1;
    return pose * 360.0f / (TOWER_FLIP_POSES + 1);
}

// 0 = in piedi, 90 = a terra. Anche la caduta va a pose fisse.
// ------------------------------------------------------------
float enemyFallAngle(const Enemy& enemy)
{
    if (enemy.alive || enemy.deathTimer <= 0.0f) return 0.0f;
    float elapsed = ENEMY_DEATH_TIME - enemy.deathTimer;
    if (elapsed >= ENEMY_FALL_TIME) return 90.0f;
    float progress = elapsed / ENEMY_FALL_TIME;
    int pose = (int)(progress * ENEMY_FALL_POSES) + 1;
    return pose * 90.0f / ENEMY_FALL_POSES;
}

// linee della griglia in spazio griglia, a coppie di vertici per GL_LINES
// ----------------------------------------------------------------------
std::vector<float> buildGridLines(int rows, int cols)
{
    std::vector<float> vertices;
    for (int c = 0; c <= cols; c++)
    {
        vertices.push_back((float)c);  vertices.push_back(0.0f);
        vertices.push_back((float)c);  vertices.push_back((float)rows);
    }
    for (int r = 0; r <= rows; r++)
    {
        vertices.push_back(0.0f);         vertices.push_back((float)r);
        vertices.push_back((float)cols);  vertices.push_back((float)r);
    }
    return vertices;
}

// un nuovo nemico sul primo waypoint ogni SPAWN_INTERVAL secondi
// --------------------------------------------------------------
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer >= SPAWN_INTERVAL) {
        spawnTimer -= SPAWN_INTERVAL;
        Enemy newEnemy;
        newEnemy.position = waypoints[0];
        newEnemy.nextWaypoint = 1;
        newEnemy.hp = ENEMY_HP;
        newEnemy.alive = true;
        newEnemy.deathTimer = 0.0f;
        enemies.push_back(newEnemy);
        enemiesSpawned++;
    }
}

// ogni nemico avanza verso il prossimo waypoint; se arriva in fondo la base perde una vita
// -----------------------------------------------------------------------------
void updateEnemies(float dt)
{
    for (Enemy& enemy : enemies) {
        if (!enemy.alive) {
            enemy.deathTimer -= dt;
            continue;
        }

        glm::vec2 toWaypoint = waypoints[enemy.nextWaypoint] - enemy.position;
        float distance = glm::length(toWaypoint);
        float step = ENEMY_SPEED * dt;

        if (distance <= step) {
            enemy.position = waypoints[enemy.nextWaypoint];
            enemy.nextWaypoint++;
            if (enemy.nextWaypoint >= (int)waypoints.size()) {
                enemy.alive = false;
                lives--;
            }
        } else {
            enemy.position += (toWaypoint / distance) * step;
        }
    }
}

// si sottrae l'intervallo invece di azzerare, così il tempo avanzato non va perso
// -----------------------------------------------------------------------------
void updateCoins(float dt)
{
    coinTimer += dt;
    if (coinTimer >= COIN_TICK_INTERVAL) {
        coins += COINS_PER_TICK;
        coinTimer -= COIN_TICK_INTERVAL;
    }
}

// Quando il cooldown è finito la rana colpisce il primo nemico vivo nel range.
// Se non c'è nessuno resta carica e colpisce appena qualcuno entra.
// -----------------------------------------------------------------------------
void updateTowers(float dt)
{
    for (Tower& tower : towers) {
        tower.flashTimer -= dt;
        tower.flipTimer -= dt;
        tower.cooldown -= dt;
        if (tower.cooldown > 0.0f) continue;

        for (Enemy& enemy : enemies) {
            if (!enemy.alive) continue;
            int enemyCol = (int)std::floor(enemy.position.x);
            int enemyRow = (int)std::floor(enemy.position.y);
            if (inTowerRange(tower, enemyCol, enemyRow)) {
                enemy.hp -= TOWER_DAMAGE;
                if (enemy.hp <= 0) {
                    enemy.alive = false;
                    enemy.deathTimer = ENEMY_DEATH_TIME;
                }
                tower.cooldown = TOWER_FIRE_INTERVAL;
                tower.flashTimer = TOWER_FLASH_TIME;
                tower.flipTimer = TOWER_FLIP_TIME;
                break;   // un colpo alla volta
            }
        }
    }
}

// celle del percorso, da un waypoint al successivo (solo tratti orizzontali o verticali)
// -----------------------------------------------------------------------------
void buildPathCells()
{
    for (int i = 0; i + 1 < (int)waypoints.size(); i++)
    {
        glm::vec2 cell = waypoints[i];
        glm::vec2 step = glm::sign(waypoints[i + 1] - cell);   // -1, 0 o +1 per asse
        while (cell != waypoints[i + 1])
        {
            pathCells.push_back(cell);
            cell += step;
        }
    }
    pathCells.push_back(waypoints.back());
}

// Cella del pavimento sotto il mouse, false se è fuori dalla griglia.
// Ray casting: si ripercorre la pipeline al contrario per ricostruire il raggio
// che parte dalla camera, e si guarda dove tocca il pavimento y = 0.
// -----------------------------------------------------------------------------
bool screenToCell(GLFWwindow* window, int& col, int& row)
{
    // mouse -> NDC. Il cursore è in punti della finestra anche su Retina,
    // quindi si usa la dimensione della finestra e non quella del framebuffer.
    double mouseX, mouseY;
    glfwGetCursorPos(window, &mouseX, &mouseY);
    int winWidth, winHeight;
    glfwGetWindowSize(window, &winWidth, &winHeight);
    if (winWidth == 0 || winHeight == 0) return false;
    float ndcX = 2.0f * (float)mouseX / winWidth - 1.0f;
    float ndcY = 1.0f - 2.0f * (float)mouseY / winHeight;

    // NDC -> mondo: un punto sul near plane e uno sul far plane, poi divisione per w
    glm::mat4 inverseViewProj = glm::inverse(projection * view);
    glm::vec4 nearPoint = inverseViewProj * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 farPoint  = inverseViewProj * glm::vec4(ndcX, ndcY,  1.0f, 1.0f);
    nearPoint /= nearPoint.w;
    farPoint  /= farPoint.w;

    // il raggio tocca il pavimento quando nearPoint.y + t * rayDir.y = 0
    glm::vec3 rayDir = glm::vec3(farPoint - nearPoint);
    if (std::fabs(rayDir.y) < 1e-6f) return false;   // parallelo al pavimento
    float t = -nearPoint.y / rayDir.y;
    if (t < 0.0f) return false;                      // il pavimento è dietro la camera
    glm::vec3 hit = glm::vec3(nearPoint) + t * rayDir;

    // inverso di gridToWorld
    col = (int)std::floor(hit.x);
    row = (int)std::floor(-hit.z);
    return col >= 0 && col < GRID_COLS && row >= 0 && row < GRID_ROWS;
}

// Disegna il quad unitario centrato in center (quadVAO già bindato).
// center è in celle se baseModel = gridModel, in pixel del font se è la matrice del testo.
// -----------------------------------------------------------------------------
void drawQuad(Shader& shader, const glm::mat4& baseModel, glm::vec2 center)
{
    glm::mat4 model = glm::translate(baseModel, glm::vec3(center, 0.0f));
    shader.setMat4("model", model);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

// stato della partita
// -------------------
bool anyEnemyFalling()
{
    for (const Enemy& enemy : enemies)
        if (!enemy.alive && enemy.deathTimer > 0.0f) return true;
    return false;
}

// nemici non ancora nati + nemici vivi in campo
int enemiesRemaining()
{
    int remaining = TOTAL_ENEMIES - enemiesSpawned;
    for (const Enemy& enemy : enemies)
        if (enemy.alive) remaining++;
    return remaining;
}

// La sconfitta si controlla prima: se l'ultimo fungo arriva in fondo e toglie l'ultima vita
// i nemici rimasti sono 0, ma la partita è persa.
// Per la vittoria si aspetta che l'ultimo fungo finisca di cadere, se no resterebbe a metà.
void updateGameState()
{
    if (lives <= 0)
        gameState = DEFEAT;
    else if (enemiesRemaining() == 0 && !anyEnemyFalling())
        gameState = VICTORY;
}

// Testo a schermo
// ---------------
// La demo Text_Rendering usa FreeType; qui bastano poche scritte maiuscole, quindi niente
// librerie né texture: ogni carattere è una griglia 5x7 ('#' = pixel acceso) e ogni pixel
// acceso è un quad. Ci sono solo i caratteri che usiamo, gli altri restano vuoti come lo spazio.

struct Glyph {
    char        character;
    const char* rows[GLYPH_H];   // rows[0] è la riga in alto
};

const Glyph FONT[] = {
    { 'A', { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" } },
    { 'C', { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." } },
    { 'D', { "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####." } },
    { 'E', { "#####", "#....", "#....", "####.", "#....", "#....", "#####" } },
    { 'F', { "#####", "#....", "#....", "####.", "#....", "#....", "#...." } },
    { 'G', { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###." } },
    { 'I', { ".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###." } },
    { 'K', { "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#" } },
    { 'L', { "#....", "#....", "#....", "#....", "#....", "#....", "#####" } },
    { 'M', { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" } },
    { 'N', { "#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#" } },
    { 'O', { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'P', { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." } },
    { 'R', { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" } },
    { 'S', { ".####", "#....", "#....", ".###.", "....#", "....#", "####." } },
    { 'T', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
    { 'U', { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'V', { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." } },
    { 'Z', { "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####" } },
    { '0', { ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###." } },
    { '1', { "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###." } },
    { '2', { ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####" } },
    { '3', { "#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###." } },
    { '4', { "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#." } },
    { '5', { "#####", "#....", "####.", "....#", "....#", "#...#", ".###." } },
    { '6', { "..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###." } },
    { '7', { "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..." } },
    { '8', { ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###." } },
    { '9', { ".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.." } },
    { ':', { ".....", "..#..", "..#..", ".....", "..#..", "..#..", "....." } },
    { '/', { "....#", "....#", "...#.", "..#..", ".#...", "#....", "#...." } },
};
const int FONT_GLYPH_COUNT = sizeof(FONT) / sizeof(FONT[0]);

// larghezza in pixel di una scritta (dopo l'ultimo carattere non c'è spazio, da qui il -1)
float textWidth(const std::string& text, float pixel)
{
    if (text.empty()) return 0.0f;
    return (text.size() * GLYPH_ADVANCE - 1) * pixel;
}

// Disegna una scritta con l'angolo in basso a sinistra in pos. pixel è il lato di un pixel del font.
// La matrice del testo ha 1 unità = 1 pixel del font, così ogni pixel acceso è un drawQuad.
// -----------------------------------------------------------------------------
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color)
{
    shader.setVec3("color", color);

    glm::mat4 textModel = glm::mat4(1.0f);
    textModel = glm::translate(textModel, glm::vec3(pos, 0.0f));
    textModel = glm::scale(textModel, glm::vec3(pixel, pixel, 1.0f));

    for (int i = 0; i < (int)text.size(); i++)
    {
        const Glyph* glyph = nullptr;
        for (int g = 0; g < FONT_GLYPH_COUNT; g++)
            if (FONT[g].character == text[i]) glyph = &FONT[g];
        if (glyph == nullptr) continue;

        float glyphX = (float)(i * GLYPH_ADVANCE);
        for (int row = 0; row < GLYPH_H; row++)
            for (int col = 0; col < GLYPH_W; col++)
                if (glyph->rows[row][col] == '#')
                {
                    // rows[0] è in alto, ma y cresce verso l'alto
                    float y = (float)(GLYPH_H - 1 - row);
                    drawQuad(shader, textModel, glm::vec2(glyphX + col + 0.5f, y + 0.5f));
                }
    }
}

// scritta grande al centro su una fascia nera semitrasparente, che si legge sopra qualsiasi cosa
// -----------------------------------------------------------------------------
void drawBanner(Shader& shader, const std::string& text, int fbWidth, int fbHeight, float pixel, glm::vec3 color)
{
    float bandHeight = (GLYPH_H + 4) * pixel;
    glm::mat4 bandModel = glm::mat4(1.0f);
    bandModel = glm::translate(bandModel, glm::vec3(fbWidth * 0.5f, fbHeight * 0.5f, 0.0f));
    bandModel = glm::scale(bandModel, glm::vec3((float)fbWidth, bandHeight, 1.0f));

    shader.setVec3("color", glm::vec3(0.0f));
    shader.setFloat("alpha", BANNER_ALPHA);
    shader.setMat4("model", bandModel);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    shader.setFloat("alpha", 1.0f);

    glm::vec2 textPos(fbWidth * 0.5f - textWidth(text, pixel) * 0.5f,
                      fbHeight * 0.5f - GLYPH_H * pixel * 0.5f);
    drawText(shader, text, textPos, pixel, color);
}
