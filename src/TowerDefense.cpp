// Tower Defense 3D - demo per il corso di Computer Graphics.
//
// Da dove viene il codice (cartella OpenGL/ con gli esempi e le demo del corso):
// - struttura di main, finestra GLFW, GLAD, render loop, deltaTime, processInput,
//   framebuffer_size_callback, VAO/VBO, luce e materiale:          Examples/Example 23/Main.cpp
// - classi Shader (shader_s.h), Model e Mesh (model.h, mesh.h):     Example 23 e demos (slide LAB 9.2)
// - caricamento e disegno dei modelli (Model ... ; model.Draw()):   demos/Loader/Main.cpp
// - blending con GL_SRC_ALPHA e HUD con glm::ortho in pixel:         demos/Text_Rendering/Main.cpp
// - stato della partita con enum GameState:                         demos/Simple_Game/Main.cpp
// - toon shading in model.fs:                                       Phong di Example 23 + lezione L07
// - click -> cella (screenToCell):                                  ray casting visto a lezione
// Il resto (logica di gioco, animazioni a pose, font a quadratini, camera sui 4 lati)
// è scritto per questo gioco.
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

// settings
// --------
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN = 40.0f;     // distanza delle scritte dell'HUD dal bordo della finestra (pixel)

// HUD (scritte a schermo). Il testo è fatto di quadratini ("pixel" del font, vedi FONT più sotto).
// La dimensione di un pixel del font dipende dall'altezza del framebuffer: così le scritte
// scalano con la finestra e su Retina (framebuffer doppio) restano della stessa grandezza apparente.
const float HUD_PIXEL_RATIO  = 1.0f / 180.0f;  // pixel del font = fbH / 180
const float BANNER_SCALE     = 2.5f;           // le scritte al centro sono 2.5 volte più grandi del contatore
const float HELP_SCALE       = 0.7f;           // i comandi in basso sono un po' più piccoli del contatore
const float WAVE_BANNER_TIME = 2.0f;           // secondi in cui resta "INIZIO ONDATA" (poi partono i nemici)
const int   GLYPH_W          = 5;              // colonne di un carattere del font
const int   GLYPH_H          = 7;              // righe di un carattere del font
const int   GLYPH_ADVANCE    = 6;              // spostamento tra un carattere e il successivo: 5 + 1 di spazio

// camera: fissa, guarda il centro della griglia dall'alto e da davanti (come lookAt di Example 23).
// Mondo: asse Y verso l'alto, griglia sul pavimento y = 0, 1 unità = 1 cella.
// La cella (col, riga) occupa x in [col, col+1] e z in [-(riga+1), -riga]: le righe crescono
// allontanandosi dalla camera (-z), così sullo schermo salgono verso l'alto.
const float CAMERA_FOV_DEG   = 45.0f;   // campo visivo verticale (gradi), come camera.Zoom degli esempi
const float CAMERA_PITCH_DEG = 45.0f;   // inclinazione della camera sul pavimento: 90 = dritta dall'alto (solo cappelli)
const float CAMERA_DISTANCE      = 14.5f;   // distanza dal centro della griglia, vista da davanti o da dietro (celle)
const float CAMERA_DISTANCE_SIDE = 16.5f;   // distanza vista dai lati: la griglia è più lunga che larga (celle)
// luce puntiforme, rispetto al centro della griglia: a sinistra, in alto e verso la camera.
// Gira insieme alla camera, così rane e funghi sono sempre illuminati dal lato di chi guarda.
const glm::vec3 LIGHT_OFFSET(-6.0f, 8.0f, 6.0f);

// lato da cui guarda la camera: 0 = davanti (vista iniziale), 1 = destra, 2 = dietro, 3 = sinistra.
// Si cambia con A e D (vedi key_callback); ogni lato è un quarto di giro attorno alla griglia.
int cameraSide = 0;

// matrici della camera: calcolate a ogni frame nel render loop,
// globali perché servono anche a screenToCell (click e anteprima) per capire la cella sotto il mouse
glm::mat4 view       = glm::mat4(1.0f);
glm::mat4 projection = glm::mat4(1.0f);

// timing
float deltaTime = 0.0f;  // tempo tra il frame corrente e il precedente (secondi)
float lastFrame = 0.0f;

// nemici
// ------
struct Enemy {
    glm::vec2 position;   // posizione attuale (spazio griglia)
    int   waypointIndex;  // indice del waypoint da raggiungere
    int   hp;             // HP
    bool  alive;          // false = arrivato alla fine o sconfitto
    float deathTimer;     // secondi che mancano alla fine dell'animazione di caduta (> 0 solo se sconfitto)
};

const int   TOTAL_ENEMIES  = 50;     // nemici da far nascere in tutta la partita
const float SPAWN_INTERVAL = 1.5f;   // secondi tra la nascita di due nemici
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 0.95f;  // lato del cappello del fungo visto dall'alto, in celle (1 = tutta la cella)

// Modello 3D del nemico (fungo, esportato da Blender).
// Ingombro letto dal .obj: x in [-1.32, 0.81], y in [0, 1.87] (altezza, verso l'alto), z in [-1.08, 1.09].
// Il pezzo più largo è il cappello (circa 2.17 di lato): lo scaliamo di ENEMY_SIZE / 2.17.
// Il piede è già a y = 0 (poggia sul pavimento); per centrarlo nella cella si sposta l'impronta in x e z.
const float ENEMY_MODEL_SIZE     = 2.17f;   // lato più lungo dell'ingombro visto dall'alto (unità del modello)
const float ENEMY_MODEL_CENTER_X = -0.255f; // centro dell'ingombro lungo x (unità del modello)
const float ENEMY_MODEL_CENTER_Z = 0.005f;  // centro dell'ingombro lungo z (unità del modello)
const int   ENEMY_HP       = 3;      // vita iniziale di ogni nemico

// Animazione di sconfitta: il fungo cade di lato, resta un attimo a terra e poi sparisce.
// Come il backflip delle rane è fatta di poche pose fisse (non di una rotazione continua).
const float ENEMY_FALL_TIME   = 0.4f;   // secondi per cadere a terra
const int   ENEMY_FALL_POSES  = 4;      // pose della caduta: 22.5°, 45°, 67.5°, 90° (= sdraiato)
const float ENEMY_GROUND_TIME = 0.4f;   // secondi in cui resta sdraiato a terra prima di sparire
const float ENEMY_DEATH_TIME  = ENEMY_FALL_TIME + ENEMY_GROUND_TIME;   // durata totale (secondi)

// Percorso fisso, scritto come centri delle caselle (col + 0.5, riga + 0.5) in spazio griglia:
// così i nemici camminano esattamente al centro delle celle.
// Il primo punto è lo spawn, l'ultimo la fine del percorso (almeno 2 punti).
// Ora: linea retta orizzontale sulla riga centrale, dalla prima all'ultima colonna.
const int PATH_ROW = GRID_ROWS / 2;   // riga del percorso -> abbiamo deciso noi che è quella centrale
std::vector<glm::vec2> waypoints = {
    glm::vec2(0.5f,             PATH_ROW + 0.5f),   // inizio del percorso (spawn)
    glm::vec2(GRID_COLS - 0.5f, PATH_ROW + 0.5f)    // fine del percorso
};
std::vector<glm::vec2> pathCells;    // centri delle celle del percorso (riempito da makePath)
std::vector<Enemy> enemies;          // tutti i nemici creati (anche quelli non più vivi)
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // parte già "pieno": il primo nemico nasce subito

// stato della partita
// -------------------
// La partita è in corso finché non si vince (tutti i nemici sconfitti) o si perde
// (sono arrivati alla fine del percorso troppi nemici: la base finisce le vite).
enum GameState { PLAYING, VICTORY, DEFEAT };   // stessa idea di GameState in demos/Simple_Game
GameState gameState = PLAYING;

const int BASE_LIVES = 10;                    // nemici che possono arrivare in fondo prima della sconfitta
int   lives = BASE_LIVES;
float waveBannerTimer = WAVE_BANNER_TIME;     // > 0: si vede "INIZIO ONDATA" e lo spawner aspetta

// monete: si guadagnano da sole col passare del tempo e si spendono per piazzare le rane
// -------------------------------------------------------------------------------------
const int   START_COINS         = 10;    // monete all'inizio della partita (bastano per 2 rane)
const int   COINS_PER_TICK      = 1;     // monete guadagnate a ogni "tick"
const float COIN_TICK_INTERVAL  = 1.0f;  // secondi tra due tick -> 1 moneta al secondo
const int   TOWER_COST          = 5;     // monete spese per piazzare una rana
int   coins     = START_COINS;
float coinTimer = 0.0f;                  // secondi accumulati dall'ultimo tick

// torri (rane): una per cella, si piazzano con il click sinistro
// --------------------------------------------------------------
struct Tower {
    int   col, row;       // cella occupata
    float cooldown;       // secondi che mancano al prossimo colpo (<= 0: pronta a colpire)
    int   rotation;       // orientamento del modello: 0..3 quarti di giro (0 = guarda avanti)
    float flashTimer;     // secondi per cui il range resta acceso dopo un attacco (<= 0: spento)
    float flipTimer;      // secondi che mancano alla fine del backflip di attacco (<= 0: ferma)
};

const int   TOWER_RANGE         = 2;     // celle colpite DAVANTI alla rana, in fila nella direzione in cui guarda
const int   TOWER_DAMAGE        = 1;     // vita tolta a ogni colpo
const float TOWER_FIRE_INTERVAL = 1.5f;  // secondi tra due colpi della stessa torre
const float TOWER_FLASH_TIME    = 0.15f; // secondi per cui il range lampeggia quando la torre attacca
const float TOWER_FLIP_TIME     = 0.5f;  // durata del backflip di attacco, in secondi
const int   TOWER_FLIP_POSES    = 4;     // pose ruotate del backflip: 72°, 144°, 216°, 288° (poi torna a 0°)
const float TOWER_SIZE          = 1.0f;  // lato più lungo della rana vista dall'alto, in celle

// Modello 3D della torre (rana + cappello, esportato da Blender).
// Ingombro letto dal .obj: x in [-1.34, 1.34], y in [-0.16, 2.07] (altezza, cappello compreso), z in [-2.29, 1.02].
// Visto DALL'ALTO l'impronta è x (larghezza ~2.7) per z (lunghezza ~3.3): la scaliamo di
// TOWER_SIZE / 3.3 così il lato più lungo riempie la cella, e la centriamo (centro in z = -0.635).
const float TOWER_MODEL_SIZE     = 3.3f;    // lato più lungo dell'impronta vista dall'alto (unità del modello)
const float TOWER_MODEL_CENTER_Z = -0.635f; // centro dell'impronta lungo z (unità del modello)
const float TOWER_MODEL_CENTER_Y = 0.5f;    // perno del backflip: centro del corpo della rana (unità del modello)
const float TOWER_MODEL_BOTTOM_Y = -0.16f;  // y dei piedi: si alza il modello di tanto, così poggia sul pavimento

std::vector<Tower> towers;

// Anteprima (preview) della torre sotto il mouse: rotazione scelta con il tasto R.
// La torre piazzata con il click prende questa rotazione.
const float PREVIEW_ALPHA   = 0.5f;   // opacità dell'anteprima (0 = invisibile, 1 = piena)
const float RANGE_ALPHA     = 0.35f;  // opacità delle caselle rosa del range
const float BANNER_ALPHA    = 0.6f;   // opacità della fascia nera dietro le scritte al centro

// colori dei modelli (material.ambient e material.diffuse del toon shader, RGB da 0 a 1)
const glm::vec3 FROG_COLOR(0.3f, 0.75f, 0.3f);    // verde rana
const glm::vec3 ENEMY_COLOR(0.9f, 0.1f, 0.1f);    // rosso fungo
int         previewRotation = 0;      // 0..3 quarti di giro

// dichiarazioni delle funzioni (definite dopo main)
// --------------------------------------------------
void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void processInput(GLFWwindow* window);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);
bool canPlaceTower(int col, int row);
glm::vec3 gridToWorld(glm::vec2 p);
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle);
glm::mat4 enemyModelMatrix(glm::vec2 position, float fallAngle);
float towerFlipAngle(const Tower& t);
float enemyFallAngle(const Enemy& e);
glm::ivec2 towerFront(int rotation);
bool inTowerRange(const Tower& t, int col, int row);
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation);
std::vector<float> makeGrid(int rows, int cols);
void makePath();
bool screenToCell(GLFWwindow* window, int& col, int& row);
void drawQuad(Shader& shader, const glm::mat4& baseModel, glm::vec2 pos);
void updateSpawner(float dt);
void updateEnemies(float dt);
void updateTowers(float dt);
void updateCoins(float dt);
int  enemiesRemaining();
bool anyEnemyFalling();
void updateGameState();
float textWidth(const std::string& text, float pixel);
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color);
void drawBanner(Shader& shader, const std::string& text, int fbW, int fbH, float pixel, glm::vec3 color);

int main()
{
    // glfw: inizializzazione e configurazione (da Example 23)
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
    glfwSetKeyCallback(window, key_callback);   // tasti R (ruota la rana), A e D (gira la camera)

    // glad: carica i puntatori alle funzioni OpenGL (da Example 23)
    // ---------------------------------------------
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cout << "Failed to initialize GLAD" << std::endl;
        return -1;
    }

    // stato globale di OpenGL: trasparenza sempre accesa (da demos/Text_Rendering).
    // colore finale = alpha * frammento + (1 - alpha) * colore già presente nel framebuffer.
    // Con alpha = 1 (quasi tutto) il frammento copre e basta; solo range, fascia del banner
    // e anteprima della rana usano alpha < 1.
    // ---------------------------------------------
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // shader 2D (griglia, percorso, range, testo). SHADER_DIR è il percorso della cartella shaders/
    // ---------------------------------------------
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
    // qualsiasi cosa "piena" (celle del percorso, range, lettere dell'HUD)
    // cambiando solo la model matrix e il colore.
    // ---------------------------------------------------------------------------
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
    // posizione: location 0, 2 float; stride 2 float
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // modelli 3D di torre e nemico: shader dedicato (posizione + normale) e classe Model
    // delle slide LAB 9.2, caricati e disegnati come in demos/Loader
    // ---------------------------------------------------------------------------
    Shader modelShader(SHADER_DIR "model.vs", SHADER_DIR "model.fs");
    Model towerModel(RESOURCES_DIR "Rana+Cappello.obj");
    Model enemyModel(RESOURCES_DIR "Mushroom.obj");   // nemico: fungo (stesso shader toon delle rane)
    // uniform che non cambiano mai: si impostano una volta sola, restano salvati nel programma shader
    modelShader.use();
    // luce: valori fissi della slide 9.1 "Light properties" (Example 23 li anima con sin(), qui no:
    // una luce che cambia colore renderebbe illeggibili le fasce del toon)
    modelShader.setVec3("light.ambient", 0.2f, 0.2f, 0.2f);
    modelShader.setVec3("light.diffuse", 0.5f, 0.5f, 0.5f);
    modelShader.setVec3("light.specular", 1.0f, 1.0f, 1.0f);
    // parte del materiale uguale per rane e funghi (lo speculare è bianco per entrambi)
    modelShader.setVec3("material.specular", 0.5f, 0.5f, 0.5f);
    modelShader.setFloat("material.shininess", 32.0f);
    // il COLORE (ambient + diffuse) invece cambia: si imposta nel render loop prima di ogni gruppo di modelli

    // percorso -> celle colorate
    makePath();

    // il tempo parte da ADESSO: senza questa riga il primo deltaTime conterebbe anche
    // i secondi di caricamento dei modelli, e la scritta iniziale e le monete "salterebbero"
    lastFrame = static_cast<float>(glfwGetTime());

    // render loop (struttura di Example 23: tempo, input, logica, disegno, swap)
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
        // la logica avanza solo a partita in corso: dopo vittoria/sconfitta la scena resta
        // "congelata" (il rendering continua, così si vedono la scena e la scritta finale)
        if (gameState == PLAYING)
        {
            // all'inizio c'è la scritta "INIZIO ONDATA": lo spawner aspetta che sparisca,
            // così il giocatore ha qualche secondo per piazzare le prime torri
            waveBannerTimer -= deltaTime;
            if (waveBannerTimer <= 0.0f)
                updateSpawner(deltaTime);
            updateEnemies(deltaTime);
            updateTowers(deltaTime);
            updateCoins(deltaTime);
            updateGameState();   // controlla se la partita è vinta o persa
        }

        // --- Dimensione reale in pixel (su Retina è il doppio della finestra) ---
        // (il viewport lo aggiorna framebuffer_size_callback; qui serve per l'aspect ratio e per l'HUD)
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbH == 0) fbH = 1;   // finestra ridotta a icona: evita la divisione per zero nell'aspect ratio
        float hudPixel = fbH * HUD_PIXEL_RATIO;   // dimensione di un "pixel" del font

        // render
        // ------
        glClearColor(0.08f, 0.09f, 0.11f, 1.0f);
        // si pulisce anche lo z-buffer: serve ai modelli 3D (rane e funghi)
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // --- Camera: view (glm::lookAt, come camera.h) e projection (glm::perspective) di Example 23,
        //     ma con la camera ferma su uno dei 4 lati ---
        // Vista da davanti la camera sta sopra il centro della griglia, alzata di CAMERA_PITCH_DEG
        // e arretrata verso +z. Per gli altri lati si gira quella posizione di cameraSide quarti di giro
        // attorno all'asse Y (verticale) che passa per il centro della griglia.
        glm::vec3 target = gridToWorld(glm::vec2(GRID_COLS * 0.5f, GRID_ROWS * 0.5f));
        float distance = CAMERA_DISTANCE;
        if (cameraSide == 1 || cameraSide == 3)
            distance = CAMERA_DISTANCE_SIDE;   // dai lati il lato lungo della griglia va in profondità
        float pitch = glm::radians(CAMERA_PITCH_DEG);
        glm::vec3 frontOffset = distance * glm::vec3(0.0f, sin(pitch), cos(pitch));   // camera vista da davanti
        glm::mat4 cameraTurn = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f * cameraSide), glm::vec3(0.0f, 1.0f, 0.0f));
        // vec4 con w = 0: è uno spostamento (direzione), non un punto, quindi la rotazione si applica e basta
        glm::vec3 cameraPos = target + glm::vec3(cameraTurn * glm::vec4(frontOffset, 0.0f));
        glm::vec3 lightPos  = target + glm::vec3(cameraTurn * glm::vec4(LIGHT_OFFSET, 0.0f));
        view = glm::lookAt(cameraPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
        projection = glm::perspective(glm::radians(CAMERA_FOV_DEG), (float)fbW / (float)fbH, 0.1f, 100.0f);

        ourShader.use();
        ourShader.setFloat("alpha", 1.0f);   // opaco, salvo dove indicato
        ourShader.setMat4("projection", projection);
        ourShader.setMat4("view", view);

        // --- Model della griglia: porta lo "spazio griglia" (x = colonna, y = riga, 1 unità = 1 cella)
        // sul pavimento del mondo. Rotazione di -90° attorno a X: (x, y, 0) -> (x, 0, -y).
        // Percorso, range e linee della griglia sono disegnati in spazio griglia e passano tutti da qui.
        glm::mat4 gridModel = glm::mat4(1.0f);
        gridModel = glm::rotate(gridModel, glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f));

        // percorso -> prima della griglia, così le linee restano sopra
        glBindVertexArray(quadVAO);
        ourShader.setVec3("color", glm::vec3(0.8f, 0.7f, 0.55f));   // marroncino chiaro
        for (const glm::vec2& c : pathCells)
            drawQuad(ourShader, gridModel, c);

        // range delle torri -> caselle rosa TRASPARENTI (quadVAO è ancora bindato)
        ourShader.setVec3("color", glm::vec3(1.0f, 0.4f, 0.7f));   // rosa
        ourShader.setFloat("alpha", RANGE_ALPHA);

        // torri piazzate: il range si vede solo per un attimo quando attaccano (lampeggio)
        for (const Tower& t : towers)
            if (t.flashTimer > 0.0f)
                drawTowerRange(ourShader, gridModel, t.col, t.row, t.rotation);

        // cella sotto il mouse: l'anteprima (range qui, modello più sotto) si mostra solo dove
        // il click piazzerebbe davvero una rana
        int hoverCol, hoverRow;
        bool showPreview = false;
        if (screenToCell(window, hoverCol, hoverRow))
            showPreview = canPlaceTower(hoverCol, hoverRow);
        if (showPreview)   // range dell'anteprima: si vede dove colpirà prima di piazzarla
            drawTowerRange(ourShader, gridModel, hoverCol, hoverRow, previewRotation);
        ourShader.setFloat("alpha", 1.0f);   // si torna opachi

        // griglia
        ourShader.setVec3("color", glm::vec3(0.75f));
        ourShader.setMat4("model", gridModel);
        glBindVertexArray(gridVAO);
        glDrawArrays(GL_LINES, 0, gridVertexCount);

        // torri -> modello 3D (rana + cappello) al centro della cella
        // ---------------------------------------------------------------
        // I modelli sono 3D, quindi serve il depth test (z-buffer): senza, i triangoli dietro
        // potrebbero essere disegnati sopra quelli davanti. Lo accendiamo solo qui: il pavimento
        // (percorso, range, griglia) sta sotto a tutto ed è già stato disegnato, così le linee
        // della griglia non "sfarfallano" con le celle del percorso che stanno sullo stesso piano.
        glEnable(GL_DEPTH_TEST);
        modelShader.use();
        modelShader.setMat4("projection", projection);
        modelShader.setMat4("view", view);
        modelShader.setVec3("light.position", lightPos);    // come lightPos di Example 23
        modelShader.setVec3("viewPos", cameraPos);          // osservatore per lo speculare = la camera
        modelShader.setFloat("alpha", 1.0f);   // torri piazzate: opache
        // materiale verde rana (il modello non ha texture). Va reimpostato a ogni frame
        // perché più sotto i funghi lo cambiano in rosso: l'uniform tiene l'ultimo valore scritto.
        modelShader.setVec3("material.ambient", FROG_COLOR);
        modelShader.setVec3("material.diffuse", FROG_COLOR);
        for (const Tower& t : towers)
        {
            modelShader.setMat4("model", towerModelMatrix(t.col, t.row, t.rotation, towerFlipAngle(t)));
            towerModel.Draw(modelShader);
        }

        // nemici -> modello 3D (fungo) con lo stesso shader toon delle rane, ma tutto rosso.
        // Il depth test è ancora acceso: anche i funghi sono 3D e hanno bisogno dello z-buffer.
        // ---------------------------------------------------------------
        modelShader.setVec3("material.ambient", ENEMY_COLOR);
        modelShader.setVec3("material.diffuse", ENEMY_COLOR);
        for (const Enemy& e : enemies)
        {
            // si disegnano i nemici vivi e quelli sconfitti che stanno ancora cadendo
            if (!e.alive && e.deathTimer <= 0.0f) continue;
            modelShader.setMat4("model", enemyModelMatrix(e.position, enemyFallAngle(e)));
            enemyModel.Draw(modelShader);
        }

        // anteprima: la rana semitrasparente sulla cella sotto il mouse, solo se lì si può piazzare.
        // Si disegna PER ULTIMA, dopo rane e funghi opachi: il blending mescola il colore del frammento
        // con quello già presente nel framebuffer, quindi ciò che sta "dietro" deve essere già disegnato.
        // (Se un fungo venisse disegnato dopo, lo z-buffer lo scarterebbe dietro la rana "fantasma".)
        if (showPreview)
        {
            modelShader.setVec3("material.ambient", FROG_COLOR);   // di nuovo verde (i funghi l'hanno cambiato)
            modelShader.setVec3("material.diffuse", FROG_COLOR);
            modelShader.setFloat("alpha", PREVIEW_ALPHA);
            modelShader.setMat4("model", towerModelMatrix(hoverCol, hoverRow, previewRotation, 0.0f));
            towerModel.Draw(modelShader);
        }
        glDisable(GL_DEPTH_TEST);

        // HUD: si torna allo shader 2D, ma con una proiezione ortografica in pixel e senza camera
        // (da demos/Text_Rendering): le scritte stanno "attaccate" allo schermo, non nel mondo.
        ourShader.use();
        ourShader.setMat4("projection", glm::ortho(0.0f, (float)fbW, 0.0f, (float)fbH));
        ourShader.setMat4("view", glm::mat4(1.0f));
        glBindVertexArray(quadVAO);

        // HUD (testo) -> per ultimo, così sta sopra a tutto. Usa lo stesso shader 2D e lo stesso quadVAO:
        // ogni lettera è una manciata di quadratini colorati (vedi drawText).
        // ---------------------------------------------------------------
        // altezza delle scritte in alto: sotto il bordo restano 2 pixel del font, poi i 7 della lettera
        float hudTextY = fbH - (2.0f + GLYPH_H) * hudPixel;
        // contatore in alto a destra, allineato al margine destro: x = fbW - MARGIN - larghezza della scritta
        std::string counter = "NEMICI: " + std::to_string(enemiesRemaining());
        glm::vec2 counterPos(fbW - MARGIN - textWidth(counter, hudPixel), hudTextY);
        drawText(ourShader, counter, counterPos, hudPixel, glm::vec3(1.0f));
        // vite della base in alto a sinistra: senza, la sconfitta arriverebbe "a sorpresa"
        std::string livesText = "VITE: " + std::to_string(lives);
        drawText(ourShader, livesText, glm::vec2(MARGIN, hudTextY), hudPixel, glm::vec3(1.0f));
        // monete al centro in alto: x = metà schermo - metà larghezza della scritta.
        // Gialle se basta per una rana, grigie se no: si capisce subito se si può piazzare.
        std::string coinsText = "MONETE: " + std::to_string(coins);
        glm::vec2 coinsPos(fbW * 0.5f - textWidth(coinsText, hudPixel) * 0.5f, hudTextY);
        glm::vec3 coinsColor = glm::vec3(0.6f);                            // grigio: troppo poche
        if (coins >= TOWER_COST) coinsColor = glm::vec3(1.0f, 0.85f, 0.2f); // giallo: si può comprare
        drawText(ourShader, coinsText, coinsPos, hudPixel, coinsColor);

        // comandi in basso, più piccoli e grigi: a sinistra, al centro e a destra come le scritte in alto
        float helpPixel = hudPixel * HELP_SCALE;
        float helpY = 2.0f * helpPixel;                 // 2 pixel del font sopra il bordo in basso
        glm::vec3 helpColor = glm::vec3(0.7f);          // grigio chiaro: si legge ma non disturba
        std::string cameraHelp = "A/D: RUOTA GRIGLIA";
        std::string rotateHelp = "R: RUOTA RANA";
        std::string placeHelp  = "CLICK: PIAZZA";
        drawText(ourShader, cameraHelp, glm::vec2(MARGIN, helpY), helpPixel, helpColor);
        drawText(ourShader, rotateHelp, glm::vec2(fbW * 0.5f - textWidth(rotateHelp, helpPixel) * 0.5f, helpY), helpPixel, helpColor);
        drawText(ourShader, placeHelp,  glm::vec2(fbW - MARGIN - textWidth(placeHelp, helpPixel), helpY), helpPixel, helpColor);

        // scritte al centro dello schermo: al massimo una alla volta
        float bannerPixel = hudPixel * BANNER_SCALE;
        if (gameState == VICTORY)
            drawBanner(ourShader, "VITTORIA", fbW, fbH, bannerPixel, glm::vec3(0.3f, 1.0f, 0.4f));    // verde
        else if (gameState == DEFEAT)
            drawBanner(ourShader, "SCONFITTA", fbW, fbH, bannerPixel, glm::vec3(1.0f, 0.3f, 0.3f));   // rosso
        else if (waveBannerTimer > 0.0f)
            drawBanner(ourShader, "INIZIO ONDATA", fbW, fbH, bannerPixel, glm::vec3(1.0f, 0.85f, 0.2f)); // giallo

        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    // libera le risorse e chiude GLFW (da Example 23)
    glDeleteVertexArrays(1, &gridVAO);
    glDeleteBuffers(1, &gridVBO);
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
    glfwTerminate();
    return 0;
}

// glfw: quando la finestra cambia dimensione (dal sistema o dall'utente) viene chiamata questa funzione
// (da Example 23)
// -------------------------------------------------------------------------------
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    // il viewport deve coincidere con le nuove dimensioni del framebuffer (NDC -> pixel);
    // su Retina width e height sono il doppio della dimensione della finestra in punti
    glViewport(0, 0, width, height);
}

// processInput: tasti controllati a ogni frame (Esc chiude la finestra) (da Example 23)
// -------------------------------------------------------------------------------
void processInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
}

// mouse_button_callback: GLFW la chiama a ogni click.
// Click sinistro -> cella sotto il mouse -> piazza una torre se la cella è dentro la griglia e libera.
// -------------------------------------------------------------------------------
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;   // solo click sinistro

    int col, row;
    if (!screenToCell(window, col, row)) return;   // click fuori dalla griglia
    if (!canPlaceTower(col, row)) return;          // qui non si può piazzare (vedi canPlaceTower)

    coins -= TOWER_COST;                           // si paga la rana

    Tower t;                        // nuova torre
    t.col = col;
    t.row = row;
    t.cooldown = 0.0f;
    t.rotation = previewRotation;   // piazzata girata come l'anteprima
    t.flashTimer = 0.0f;            // range spento finché non attacca
    t.flipTimer = TOWER_FLIP_TIME;  // backflip appena piazzata
    towers.push_back(t);
}

// key_callback: GLFW la chiama una volta per ogni pressione/rilascio di un tasto.
// A differenza di glfwGetKey in processInput (che dice se il tasto è giù in QUESTO frame),
// qui riceviamo il singolo evento GLFW_PRESS: tenendo premuto un tasto si fa un solo passo.
// R = ruota l'anteprima della rana, D / A = sposta la camera sul lato a destra / a sinistra.
// -------------------------------------------------------------------------------
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action != GLFW_PRESS) return;

    if (key == GLFW_KEY_R)
        previewRotation = (previewRotation + 1) % 4;   // 0 -> 1 -> 2 -> 3 -> 0
    if (key == GLFW_KEY_D)
        cameraSide = (cameraSide + 1) % 4;             // davanti -> destra -> dietro -> sinistra
    if (key == GLFW_KEY_A)
        cameraSide = (cameraSide + 3) % 4;             // +3 = -1 senza numeri negativi
}

// canPlaceTower: true se nella cella si può mettere una torre adesso: partita in corso,
// monete sufficienti, cella non sul percorso e non già occupata.
// Serve sia al click (piazzamento) sia all'anteprima (si mostra solo dove il click funzionerebbe).
// -------------------------------------------------------------------------------
bool canPlaceTower(int col, int row)
{
    if (gameState != PLAYING) return false;   // partita finita: niente più torri
    if (coins < TOWER_COST) return false;     // monete insufficienti

    // non sul percorso
    for (const glm::vec2& p : pathCells)
        if ((int)std::floor(p.x) == col && (int)std::floor(p.y) == row) return false;

    for (const Tower& t : towers)   // non su una cella già occupata (max 1 torre)
        if (t.col == col && t.row == row) return false;

    return true;
}

// towerFront: direzione (in celle) in cui guarda una torre con la rotazione data.
// Con rotation = 0 la testa della rana (dove sta il cappello, z negativa nel .obj) finisce
// in alto sullo schermo, cioè verso le righe crescenti. Ogni quarto di giro è in senso orario:
// su -> destra -> giù -> sinistra.
// -------------------------------------------------------------------------------
glm::ivec2 towerFront(int rotation)
{
    const glm::ivec2 directions[4] = {
        glm::ivec2( 0,  1),   // 0: su
        glm::ivec2( 1,  0),   // 1: destra
        glm::ivec2( 0, -1),   // 2: giù
        glm::ivec2(-1,  0)    // 3: sinistra
    };
    return directions[rotation];
}

// inTowerRange: true se la cella (col, row) è nel range della torre, cioè una delle
// TOWER_RANGE celle in fila DAVANTI alla rana: (t.col, t.row) + front * k, con k = 1 .. TOWER_RANGE.
// -------------------------------------------------------------------------------
bool inTowerRange(const Tower& t, int col, int row)
{
    glm::ivec2 front = towerFront(t.rotation);
    for (int k = 1; k <= TOWER_RANGE; k++)
        if (col == t.col + front.x * k && row == t.row + front.y * k)
            return true;
    return false;
}

// drawTowerRange: colora le TOWER_RANGE celle davanti alla torre (solo quelle dentro la griglia).
// Il quadVAO, il colore e l'alpha devono essere già impostati da chi la chiama.
// -------------------------------------------------------------------------------
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation)
{
    glm::ivec2 front = towerFront(rotation);
    for (int k = 1; k <= TOWER_RANGE; k++) {
        int c = col + front.x * k;
        int r = row + front.y * k;
        if (c < 0 || c >= GRID_COLS || r < 0 || r >= GRID_ROWS) continue;
        drawQuad(shader, gridModel, glm::vec2(c + 0.5f, r + 0.5f));
    }
}

// gridToWorld: punto in spazio griglia (x = colonna, y = riga, in celle) -> punto sul pavimento del mondo.
// È la stessa trasformazione di gridModel, scritta per un punto solo: (x, y) -> (x, 0, -y).
// -------------------------------------------------------------------------------
glm::vec3 gridToWorld(glm::vec2 p)
{
    return glm::vec3(p.x, 0.0f, -p.y);
}

// towerModelMatrix: model matrix del modello 3D della torre nella cella (col, row),
// girato di rotation quarti di giro e ribaltato all'indietro di flipAngle gradi (backflip, 0 = fermo).
// -------------------------------------------------------------------------------
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle)
{
    // sul vertice agisce prima l'ultima trasformazione scritta, quindi si legge dal basso:
    // centra l'impronta -> backflip attorno al centro della rana (perno: sposta, ruota, rimetti)
    // -> gira di rotation quarti di giro attorno a Y (verticale; angolo negativo = senso orario visto dall'alto)
    // -> alza i piedi a y = 0 -> scala da unità del modello a celle -> sposta al centro della cella.
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, gridToWorld(glm::vec2(col + 0.5f, row + 0.5f)));
    model = glm::scale(model, glm::vec3(TOWER_SIZE / TOWER_MODEL_SIZE));
    model = glm::translate(model, glm::vec3(0.0f, -TOWER_MODEL_BOTTOM_Y, 0.0f));          // piedi sul pavimento
    model = glm::rotate(model, glm::radians(-90.0f * rotation), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::translate(model, glm::vec3(0.0f, TOWER_MODEL_CENTER_Y, 0.0f));             // perno: riporta il centro
    model = glm::rotate(model, glm::radians(flipAngle), glm::vec3(1.0f, 0.0f, 0.0f));       // backflip
    model = glm::translate(model, glm::vec3(0.0f, -TOWER_MODEL_CENTER_Y, 0.0f));            // perno: centro nell'origine
    model = glm::translate(model, glm::vec3(0.0f, 0.0f, -TOWER_MODEL_CENTER_Z));
    return model;
}

// enemyModelMatrix: model matrix del modello 3D del nemico (fungo) nella posizione position
// (spazio griglia, la stessa di Enemy::position: il fungo si muove in modo continuo, non a celle).
// È la stessa idea di towerModelMatrix, senza rotazioni orizzontali né backflip.
// -------------------------------------------------------------------------------
glm::mat4 enemyModelMatrix(glm::vec2 position, float fallAngle)
{
    // si legge dal basso, come per la rana:
    // caduta attorno al piede (in Blender il piede è nell'origine; angolo positivo = cade verso -x, a sinistra)
    // -> centra l'impronta in x e z -> scala da unità del modello a celle -> sposta nella posizione.
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, gridToWorld(position));
    model = glm::scale(model, glm::vec3(ENEMY_SIZE / ENEMY_MODEL_SIZE));
    model = glm::translate(model, glm::vec3(-ENEMY_MODEL_CENTER_X, 0.0f, -ENEMY_MODEL_CENTER_Z));
    model = glm::rotate(model, glm::radians(fallAngle), glm::vec3(0.0f, 0.0f, 1.0f));   // caduta
    return model;
}

// towerFlipAngle: angolo del backflip della rana in questo momento (0 = ferma).
// Il giro è diviso in TOWER_FLIP_POSES + 1 parti (360 / 5 = 72°): si mostra una posa alla volta,
// 72°, 144°, 216°, 288°, scelta in base a quanto tempo è passato. Finito il tempo si torna a 0.
// -------------------------------------------------------------------------------
float towerFlipAngle(const Tower& t)
{
    if (t.flipTimer <= 0.0f) return 0.0f;
    float progress = 1.0f - t.flipTimer / TOWER_FLIP_TIME;   // 0 = inizio, 1 = fine
    int pose = (int)(progress * TOWER_FLIP_POSES) + 1;       // 1 .. TOWER_FLIP_POSES
    return pose * 360.0f / (TOWER_FLIP_POSES + 1);
}

// enemyFallAngle: angolo di caduta del fungo in questo momento (0 = in piedi, 90 = sdraiato).
// Nei primi ENEMY_FALL_TIME secondi pose fisse (22.5°, 45°, 67.5°, 90°), poi resta a terra.
// -------------------------------------------------------------------------------
float enemyFallAngle(const Enemy& e)
{
    if (e.alive || e.deathTimer <= 0.0f) return 0.0f;
    float elapsed = ENEMY_DEATH_TIME - e.deathTimer;          // secondi dall'inizio della caduta
    if (elapsed >= ENEMY_FALL_TIME) return 90.0f;             // già a terra
    float progress = elapsed / ENEMY_FALL_TIME;               // 0 = inizio, 1 = a terra
    int pose = (int)(progress * ENEMY_FALL_POSES) + 1;        // 1 .. ENEMY_FALL_POSES
    return pose * 90.0f / ENEMY_FALL_POSES;
}

// makeGrid: crea i vertici della griglia in "spazio griglia" (1 unità = 1 cella,
// origine in basso a sinistra). Ogni linea e colonna è una coppia di vertici (x, y),
// da disegnare con GL_LINES.
// ---------------------------------------------------------------
std::vector<float> makeGrid(int rows, int cols)
{
    std::vector<float> v;
    for (int c = 0; c <= cols; c++)   // cols+1 linee verticali: da (c, 0) a (c, rows)
    {
        v.push_back((float)c);  v.push_back(0.0f);
        v.push_back((float)c);  v.push_back((float)rows);
    }
    for (int r = 0; r <= rows; r++)   // rows+1 linee orizzontali: da (0, r) a (cols, r)
    {
        v.push_back(0.0f);         v.push_back((float)r);
        v.push_back((float)cols);  v.push_back((float)r);
    }
    return v;
}

// updateSpawner: ogni SPAWN_INTERVAL secondi crea un nemico sul primo waypoint
// ------------------------------------------------------------------------------
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer >= SPAWN_INTERVAL) {
        spawnTimer -= SPAWN_INTERVAL;
        Enemy e;                        // nuovo nemico
        e.position = waypoints[0];
        e.waypointIndex = 1;
        e.hp = ENEMY_HP;
        e.alive = true;
        e.deathTimer = 0.0f;            // non sta cadendo
        enemies.push_back(e);
        enemiesSpawned++;
    }
}

// updateEnemies: sposta ogni nemico verso il suo prossimo waypoint
// ------------------------------------------------------------------------------
void updateEnemies(float dt)
{
    for (Enemy& e : enemies) {
        // i nemici sconfitti non si muovono più: avanza solo il timer dell'animazione di caduta
        if (!e.alive) {
            e.deathTimer -= dt;
            continue;
        }

        glm::vec2 dir = waypoints[e.waypointIndex] - e.position;   // quanto manca al waypoint
        float dist = glm::length(dir);

        float step = ENEMY_SPEED * dt;
        if (dist <= step) {
            e.position = waypoints[e.waypointIndex];   // abbastanza vicino: lo mettiamo direttamente lì
            e.waypointIndex++;                         // e si passa al waypoint successivo
            if (e.waypointIndex >= (int)waypoints.size()) {
                e.alive = false;                       // fine del percorso: il nemico sparisce...
                lives--;                               // ...e la base perde una vita
            }
        } else {
            e.position += (dir / dist) * step;
        }
    }
}

// updateCoins: guadagno passivo di monete, con un timer come updateSpawner.
// Si toglie l'intervallo invece di azzerare: il tempo "avanzato" non va perso e il ritmo resta esatto.
// ------------------------------------------------------------------------------
void updateCoins(float dt)
{
    coinTimer += dt;
    if (coinTimer >= COIN_TICK_INTERVAL) {
        coins += COINS_PER_TICK;
        coinTimer -= COIN_TICK_INTERVAL;
    }
}

// updateTowers: ogni torre, quando il cooldown è scaduto, colpisce il primo nemico
// vivo che si trova nel suo range (vedi inTowerRange), poi riparte il cooldown.
// Se nessun nemico è a tiro il cooldown resta scaduto: la torre colpisce appena qualcuno entra.
// A ogni colpo si accende flashTimer: il render loop disegna il range finché è > 0 (lampeggio).
// ------------------------------------------------------------------------------
void updateTowers(float dt)
{
    for (Tower& t : towers) {
        t.flashTimer -= dt;
        t.flipTimer -= dt;
        t.cooldown -= dt;
        if (t.cooldown > 0.0f) continue;
        for (Enemy& e : enemies) {
            if (!e.alive) continue;
            int col = (int)std::floor(e.position.x);   // cella in cui si trova il nemico
            int row = (int)std::floor(e.position.y);
            if (inTowerRange(t, col, row)) {
                e.hp -= TOWER_DAMAGE;
                if (e.hp <= 0) {
                    e.alive = false;                    // sconfitto: per la logica non esiste più...
                    e.deathTimer = ENEMY_DEATH_TIME;    // ...ma si vede ancora mentre cade (animazione)
                }
                t.cooldown = TOWER_FIRE_INTERVAL;
                t.flashTimer = TOWER_FLASH_TIME;        // accende il lampeggio del range
                t.flipTimer = TOWER_FLIP_TIME;          // fa partire il backflip
                break;                                  // un colpo alla volta
            }
        }
    }
}

// makePath: celle del percorso, da un waypoint al successivo, una cella alla volta (tratti orizzontali o verticali)
// ------------------------------------------------------------------------------
void makePath()
{
    for (int i = 0; i + 1 < (int)waypoints.size(); i++)
    {
        glm::vec2 c = waypoints[i];
        glm::vec2 step = glm::sign(waypoints[i + 1] - c);   // -1, 0 o +1 per asse
        while (c != waypoints[i + 1])
        {
            pathCells.push_back(c);   // cella corrente
            c += step;                // cella successiva verso il prossimo waypoint
        }
    }
    pathCells.push_back(waypoints.back());
}

// screenToCell: cella del pavimento sotto il mouse (false = fuori dalla griglia).
// È la pipeline percorsa AL CONTRARIO (ray casting visto a lezione): dal punto sullo schermo si ricostruisce
// il raggio che parte dalla camera, e si cerca dove tocca il pavimento y = 0.
// ------------------------------------------------------------------------------
bool screenToCell(GLFWwindow* window, int& col, int& row)
{
    // 1) mouse (punti della finestra, origine in alto a sinistra) -> NDC [-1, 1] (y verso l'alto).
    //    Si usa la dimensione della finestra e non del framebuffer: il mouse è in punti anche su Retina.
    double xpos, ypos;
    glfwGetCursorPos(window, &xpos, &ypos);
    int winW, winH;
    glfwGetWindowSize(window, &winW, &winH);
    if (winW == 0 || winH == 0) return false;   // finestra ridotta a icona
    float ndcX = 2.0f * (float)xpos / winW - 1.0f;
    float ndcY = 1.0f - 2.0f * (float)ypos / winH;

    // 2) NDC -> mondo con l'inversa di projection * view: un punto sul near plane (z = -1)
    //    e uno sul far plane (z = +1). Poi la divisione prospettica al contrario (si divide per w).
    glm::mat4 invVP = glm::inverse(projection * view);
    glm::vec4 pNear = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
    glm::vec4 pFar  = invVP * glm::vec4(ndcX, ndcY,  1.0f, 1.0f);
    pNear /= pNear.w;
    pFar  /= pFar.w;

    // 3) raggio da pNear verso pFar; tocca il pavimento quando y = 0: pNear.y + t * dir.y = 0
    glm::vec3 dir = glm::vec3(pFar - pNear);
    if (std::fabs(dir.y) < 1e-6f) return false;   // raggio parallelo al pavimento: non lo tocca mai
    float t = -pNear.y / dir.y;
    if (t < 0.0f) return false;                   // il raggio sale: il pavimento è dietro la camera
    glm::vec3 hit = glm::vec3(pNear) + t * dir;

    // 4) punto del pavimento -> cella (l'inverso di gridToWorld: colonna = x, riga = -z)
    col = (int)std::floor(hit.x);
    row = (int)std::floor(-hit.z);
    return col >= 0 && col < GRID_COLS && row >= 0 && row < GRID_ROWS;
}

// drawQuad: disegna il quad unitario (lato 1) centrato in pos (il quadVAO deve essere già bindato).
// pos è nelle unità di baseModel: celle se baseModel = gridModel (pavimento),
// pixel del font se baseModel = textModel (scritte dell'HUD). In entrambi i casi il quad è grande 1 unità.
// model = baseModel * translate
// ------------------------------------------------------------------------------
void drawQuad(Shader& shader, const glm::mat4& baseModel, glm::vec2 pos)
{
    glm::mat4 model = baseModel;
    model = glm::translate(model, glm::vec3(pos, 0.0f));
    shader.setMat4("model", model);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

// stato della partita
// -------------------

// anyEnemyFalling: true se almeno un nemico sconfitto sta ancora facendo l'animazione di caduta.
// ------------------------------------------------------------------------------
bool anyEnemyFalling()
{
    for (const Enemy& e : enemies)
        if (!e.alive && e.deathTimer > 0.0f) return true;
    return false;
}

// enemiesRemaining: nemici ancora da affrontare = quelli non ancora nati + quelli vivi sulla griglia.
// È il numero mostrato dal contatore in alto a destra.
// ------------------------------------------------------------------------------
int enemiesRemaining()
{
    int remaining = TOTAL_ENEMIES - enemiesSpawned;   // non ancora usciti dallo spawn
    for (const Enemy& e : enemies)
        if (e.alive) remaining++;                     // già in campo
    return remaining;
}

// updateGameState: decide se la partita è finita. Si chiama dopo gli update dei nemici e delle torri,
// quando il frame ha già applicato danni e arrivi in fondo al percorso.
// La sconfitta si controlla PRIMA: se l'ultimo nemico arriva in fondo e toglie l'ultima vita,
// i nemici rimasti sono 0 ma la partita è persa, non vinta.
// ------------------------------------------------------------------------------
void updateGameState()
{
    if (lives <= 0)
        gameState = DEFEAT;
    else if (enemiesRemaining() == 0 && !anyEnemyFalling())
        gameState = VICTORY;   // si aspetta che l'ultimo fungo finisca di cadere, altrimenti
                               // la logica si fermerebbe e il fungo resterebbe "congelato" a metà caduta
}

// testo a schermo (font bitmap 5x7)
// ---------------------------------
// Scritto per questo gioco: la demo Text_Rendering usa FreeType, qui invece niente librerie
// di testo né texture: ogni carattere è una griglia di 5 colonne x 7 righe,
// scritta qui sotto come 7 stringhe ('#' = pixel acceso, '.' = spento), dalla riga in ALTO.
// Per disegnare un carattere si disegna un quadratino (il quadVAO di sempre) per ogni '#'.
// Sono necessari pochi quad per lettera (circa 15): con poche scritte a schermo va benissimo.
// Ci sono solo i caratteri che servono al gioco; un carattere mancante viene lasciato vuoto (come lo spazio).
// ------------------------------------------------------------------------------

struct Glyph {
    char        c;
    const char* rows[GLYPH_H];   // rows[0] = riga in alto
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
const int FONT_SIZE = sizeof(FONT) / sizeof(FONT[0]);   // numero di caratteri nella tabella

// textWidth: larghezza in pixel del framebuffer di una scritta disegnata con drawText.
// Serve per allineare il testo a destra o centrarlo. L'ultimo carattere non ha lo spazio dopo, quindi -1.
// ------------------------------------------------------------------------------
float textWidth(const std::string& text, float pixel)
{
    if (text.empty()) return 0.0f;
    return (text.size() * GLYPH_ADVANCE - 1) * pixel;
}

// drawText: disegna una scritta con il font qui sopra.
// pos   = angolo in basso a sinistra della scritta, in pixel del framebuffer
// pixel = lato di un "pixel" del font, in pixel del framebuffer (dimensione del testo)
// Lo shader 2D deve essere attivo e il quadVAO bindato.
//
// Trucco: costruiamo una model matrix "spazio testo" (translate + scale, come un quad qualsiasi):
// 1 unità = 1 pixel del font, origine nell'angolo in basso a sinistra della scritta.
// Così ogni pixel acceso si disegna con drawQuad, passando il suo centro (colonna + 0.5, riga + 0.5).
// ------------------------------------------------------------------------------
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color)
{
    shader.setVec3("color", color);

    // translate poi scale: sul vertice agisce prima la scala (unità del font -> pixel), poi lo spostamento
    glm::mat4 textModel = glm::mat4(1.0f);
    textModel = glm::translate(textModel, glm::vec3(pos, 0.0f));
    textModel = glm::scale(textModel, glm::vec3(pixel, pixel, 1.0f));

    for (int i = 0; i < (int)text.size(); i++)
    {
        // cerca il carattere nella tabella (ricerca lineare: la tabella è piccolissima)
        const Glyph* glyph = nullptr;
        for (int g = 0; g < FONT_SIZE; g++)
            if (FONT[g].c == text[i]) glyph = &FONT[g];
        if (glyph == nullptr) continue;   // spazio o carattere non disegnabile: si lascia vuoto

        float x0 = (float)(i * GLYPH_ADVANCE);   // colonna di partenza del carattere
        for (int r = 0; r < GLYPH_H; r++)
            for (int c = 0; c < GLYPH_W; c++)
                if (glyph->rows[r][c] == '#')
                {
                    // rows[0] è la riga in ALTO, ma in spazio testo y cresce verso l'alto:
                    // la riga r si trova all'altezza (GLYPH_H - 1 - r)
                    float y = (float)(GLYPH_H - 1 - r);
                    drawQuad(shader, textModel, glm::vec2(x0 + c + 0.5f, y + 0.5f));
                }
    }
}

// drawBanner: scritta grande al centro dello schermo ("INIZIO ONDATA", "VITTORIA", "SCONFITTA")
// sopra una fascia scura semitrasparente, così si legge anche sopra griglia, rane e nemici.
// ------------------------------------------------------------------------------
void drawBanner(Shader& shader, const std::string& text, int fbW, int fbH, float pixel, glm::vec3 color)
{
    // fascia: tutta la larghezza dello schermo, alta quanto il testo + 2 pixel del font sopra e sotto.
    // Il quad unitario è centrato nell'origine: translate al centro dello schermo, poi scale non uniforme.
    float bandH = (GLYPH_H + 4) * pixel;
    glm::mat4 band = glm::mat4(1.0f);
    band = glm::translate(band, glm::vec3(fbW * 0.5f, fbH * 0.5f, 0.0f));
    band = glm::scale(band, glm::vec3((float)fbW, bandH, 1.0f));

    // fascia nera semitrasparente (stessa trasparenza del range: uniform alpha)
    shader.setVec3("color", glm::vec3(0.0f));   // nero
    shader.setFloat("alpha", BANNER_ALPHA);
    shader.setMat4("model", band);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    shader.setFloat("alpha", 1.0f);             // il testo è opaco

    // testo centrato: angolo in basso a sinistra = centro dello schermo - metà larghezza / metà altezza
    glm::vec2 pos(fbW * 0.5f - textWidth(text, pixel) * 0.5f,
                  fbH * 0.5f - GLYPH_H * pixel * 0.5f);
    drawText(shader, text, pos, pixel, color);
}
