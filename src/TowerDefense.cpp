#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "shader_s.h"
#include "stb_image.h"
#include "model.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

//Definizione funzioni
void processInput(GLFWwindow* window);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);
bool canPlaceTower(int col, int row);
glm::mat4 towerModelMatrix(int col, int row, int rotation);
glm::ivec2 towerFront(int rotation);
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation);
std::vector<float> makeGrid(int rows, int cols);
unsigned int loadTexture(const char* path);
void makePath();
bool screenToCell(GLFWwindow* window, int& col, int& row);
void setStyle(Shader& shader, glm::vec3 color, unsigned int texture);
void drawQuad(Shader& shader, const glm::mat4& gridModel, glm::vec2 pos, float size);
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

// DEFINIZIONE NEMICI 
// ---------------------------------------------------------------
struct Enemy {
    glm::vec2 position;   // posizione attuale (spazio griglia)
    int   waypointIndex;  // indice del waypoint da raggiungere
    float speed;          // celle attraversate al secondo
    int   hp;             // HP
    bool  alive;          // false = arrivato alla fine o sconfitto
};

const int   TOTAL_ENEMIES  = 10;     //Numero di nemici da spawnare nel round
const float SPAWN_INTERVAL = 1.5f;   // tempo spawn tra due nemici 
const float ENEMY_SPEED    = 2.0f;   // celle al secondo
const float ENEMY_SIZE     = 1.0f;   // lato del quadratino, in celle
const int   ENEMY_HP       = 3;      // vita iniziale di ogni nemico

// Percorso fisso, scritto come centri delle caselle (col + 0.5, riga + 0.5):
// così i nemici restano allineati alla griglia qualunque sia la sua dimensione sullo schermo.
// Il primo punto è lo spawn, l'ultimo la fine del percorso (almeno 2 punti).
// Ora: linea retta orizzontale sulla riga centrale, dalla prima all'ultima colonna.
const int PATH_ROW = GRID_ROWS / 2;   // riga del percorso -> abbiamo deciso noi che è quella centrale
std::vector<glm::vec2> waypoints = {
    glm::vec2(0.5f,             PATH_ROW + 0.5f), //setto l'inizio del percorso  
    glm::vec2(GRID_COLS - 0.5f, PATH_ROW + 0.5f) //setto la fine del percorso 
};
std::vector<glm::vec2> pathCells;    // centri delle celle del percorso (riempito da makePath)
std::vector<Enemy> enemies;          // tutti i nemici creati (anche quelli non più vivi)
int   enemiesSpawned = 0;
float spawnTimer = SPAWN_INTERVAL;   // parte già "pieno": il primo nemico nasce subito

// TORRI: una per cella si piazzano con click 
// ---------------------------------------------------------------
struct Tower {
    int   col, row;       // cella occupata
    float cooldown;       // secondi che mancano al prossimo colpo (<= 0: pronta a colpire)
    int   rotation;       // orientamento del modello: 0..3 quarti di giro (0 = guarda avanti)
    float flashTimer;     // secondi per cui il range resta acceso dopo un attacco (<= 0: spento)
};

const int   TOWER_RANGE         = 2;     // celle colpite DAVANTI alla rana, in fila nella direzione in cui guarda
const int   TOWER_DAMAGE        = 1;     // vita tolta a ogni colpo
const float TOWER_FIRE_INTERVAL = 1.5f;  // secondi tra due colpi della stessa torre
const float TOWER_FLASH_TIME    = 0.15f; // secondi per cui il range lampeggia (e la rana rincula) quando attacca
const float TOWER_RECOIL        = 0.15f; // di quanto la rana si sposta indietro quando attacca, in celle
const float TOWER_SIZE          = 1.0f;  // lato del quadratino, in celle

// Modello 3D della torre (rana + cappello, esportato da Blender).
// Ingombro letto dal .obj: x in [-1.34, 1.34], z in [-2.29, 1.02] (y è l'altezza, verso l'alto).
// Visto DALL'ALTO l'impronta è x (larghezza ~2.7) per z (lunghezza ~3.3): la scaliamo di
// TOWER_SIZE / 3.3 così il lato più lungo riempie la cella, e la centriamo (centro in z = -0.635).
const float TOWER_MODEL_SIZE     = 3.3f;    // lato più lungo dell'impronta vista dall'alto (unità del modello)
const float TOWER_MODEL_CENTER_Z = -0.635f; // centro dell'impronta lungo z (unità del modello)

std::vector<Tower> towers;

// Anteprima (preview) della torre sotto il mouse: rotazione scelta con il tasto R.
// La torre piazzata con il click prende questa rotazione.
const float PREVIEW_ALPHA   = 0.5f;   // opacità dell'anteprima (0 = invisibile, 1 = piena)
int         previewRotation = 0;      // 0..3 quarti di giro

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
    glfwSetKeyCallback(window, key_callback);   // tasto R: ruota l'anteprima della torre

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
        // posizione      // coordinate texture
        -0.5f, -0.5f,     0.0f, 0.0f,
         0.5f, -0.5f,     1.0f, 0.0f,
         0.5f,  0.5f,     1.0f, 1.0f,
        -0.5f, -0.5f,     0.0f, 0.0f,
         0.5f,  0.5f,     1.0f, 1.0f,
        -0.5f,  0.5f,     0.0f, 1.0f
    };
    unsigned int quadVBO, quadVAO;
    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    // posizione: location 0, 2 float; stride 4 float
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    // coordinate texture: location 1, 2 float, dopo i 2 della posizione
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // texture dei nemici (0 = immagine mancante -> quadratino colorato)
    // ---------------------------------------------------------------------------
    unsigned int enemyTexture = loadTexture(ASSETS_DIR "nemico.png");
    ourShader.use();
    ourShader.setInt("texture1", 0);   // il sampler legge dalla texture unit 0
    glActiveTexture(GL_TEXTURE0);

    // modello 3D della torre: shader dedicato (posizione + normale) e classe Model delle slide 9.2
    // ---------------------------------------------------------------------------
    Shader modelShader(SHADER_DIR "model.vs", SHADER_DIR "model.fs");
    Model towerModel(RESOURCES_DIR "Rana+Cappello.obj");
    // uniform che non cambiano mai: si impostano una volta sola, restano salvati nel programma shader
    modelShader.use();
    modelShader.setMat4("view", glm::mat4(1.0f));   // nessuna camera: guardiamo lungo -z
    // luce: valori fissi della slide 9.1 "Light properties" (Example 23 li anima con sin(), qui no:
    // una luce che cambia colore renderebbe illeggibili le fasce del toon)
    modelShader.setVec3("light.ambient", 0.2f, 0.2f, 0.2f);
    modelShader.setVec3("light.diffuse", 0.5f, 0.5f, 0.5f);
    modelShader.setVec3("light.specular", 1.0f, 1.0f, 1.0f);
    // materiale come in Example 23, ma verde rana (il modello non ha texture)
    modelShader.setVec3("material.ambient", 0.3f, 0.75f, 0.3f);
    modelShader.setVec3("material.diffuse", 0.3f, 0.75f, 0.3f);
    modelShader.setVec3("material.specular", 0.5f, 0.5f, 0.5f);
    modelShader.setFloat("material.shininess", 32.0f);

// percorso -> celle colorate
    makePath();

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
        // si pulisce anche lo z-buffer: serve ai modelli 3D delle torri
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        ourShader.use();

        // --- Projection ortografica: pixel [0,fbW]x[0,fbH] -> NDC [-1,1]x[-1,1] ---
        // near/far larghi (-1000, 1000): i modelli 3D delle torri hanno spessore in z (in pixel)
        // e con i valori di default (-1, 1) verrebbero tagliati. Per la scena piatta (z = 0) non cambia nulla.
        glm::mat4 projection = glm::ortho(0.0f, (float)fbW, 0.0f, (float)fbH, -1000.0f, 1000.0f);
        ourShader.setMat4("projection", projection);

        // --- Model della griglia: scrivi translate poi scale -> sul vertice agisce prima la scala ---
        // (porta lo spazio griglia, 1 unità = 1 cella, nei pixel del framebuffer)
        glm::mat4 gridModel = glm::mat4(1.0f);
        gridModel = glm::translate(gridModel, glm::vec3(origin, 0.0f));
        gridModel = glm::scale(gridModel, glm::vec3(cell, cell, 1.0f));

         // percorso -> prima della griglia, così le linee restano sopra
         glBindVertexArray(quadVAO);
         setStyle(ourShader, glm::vec3(0.8f, 0.7f, 0.55f), 0);   // marroncino chiaro
        for (const glm::vec2& c : pathCells)
             drawQuad(ourShader, gridModel, c, 1.0f);

        // range delle torri -> caselle colorate TRASPARENTI (quadVAO è ancora bindato)
        setStyle(ourShader, glm::vec3(1.0f, 0.4f, 0.7f), 0);   // rosa

        glEnable(GL_BLEND);                                       //accendi  trasparenza
        glBlendColor(0.0f, 0.0f, 0.0f, 0.35f);                       // 0.35 = quanto è "forte" il colore
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA); // mix colore e sfondo

        // torri piazzate: il range si vede solo per un attimo quando attaccano (lampeggio)
        for (const Tower& t : towers)
            if (t.flashTimer > 0.0f)
                drawTowerRange(ourShader, gridModel, t.col, t.row, t.rotation);

        // cella sotto il mouse: serve per l'anteprima (range qui, modello più sotto)
        int hoverCol, hoverRow;
        bool showPreview = screenToCell(window, hoverCol, hoverRow) && canPlaceTower(hoverCol, hoverRow);
        if (showPreview)   // range dell'anteprima: si vede dove colpirà prima di piazzarla
            drawTowerRange(ourShader, gridModel, hoverCol, hoverRow, previewRotation);

        glDisable(GL_BLEND);                                         //spegni

        // griglia
        setStyle(ourShader, glm::vec3(0.75f), 0);
        ourShader.setMat4("model", gridModel);
        glBindVertexArray(gridVAO);
        glDrawArrays(GL_LINES, 0, gridVertexCount);

        // torri -> modello 3D (rana + cappello) al centro della cella
        // ---------------------------------------------------------------
        // Il modello è 3D, quindi serve il depth test (z-buffer): senza, i triangoli dietro
        // potrebbero essere disegnati sopra quelli davanti. Lo accendiamo solo qui:
        // il resto della scena è piatto (z = 0) e viene disegnato nell'ordine del codice.
        glEnable(GL_DEPTH_TEST);
        modelShader.use();
        modelShader.setMat4("projection", projection);   // la stessa della scena 2D
        // Luce puntiforme (come lightPos di Example 23) in coordinate pixel: sopra l'angolo
        // in alto a sinistra della griglia, 3 celle "fuori dallo schermo" verso l'osservatore (+z).
        // Si ricalcola a ogni frame perché origin e cell cambiano se si ridimensiona la finestra.
        modelShader.setVec3("light.position", glm::vec3(origin.x, origin.y + gridH, 3.0f * cell));
        // Posizione dell'osservatore per lo speculare. Con la proiezione ortografica non c'è una
        // camera vera: la mettiamo sopra il centro dello schermo, lontano lungo +z (direzione di vista -z).
        modelShader.setVec3("viewPos", glm::vec3(fbW * 0.5f, fbH * 0.5f, 1000.0f));
        modelShader.setFloat("alpha", 1.0f);   // torri piazzate: opache
        for (const Tower& t : towers)
        {
            glm::mat4 model = towerModelMatrix(t.col, t.row, t.rotation);
            // animazione di attacco (rinculo): mentre il range lampeggia la rana è spostata
            // indietro, cioè nel verso opposto a dove guarda (-front), di TOWER_RECOIL celle.
            // È UNA traslazione messa a SINISTRA della model matrix: agisce per ultima,
            // quando la rana è già in pixel sulla sua cella. Finito il lampeggio non la si
            // applica più e la rana torna da sola nella posizione di partenza, perché
            // la model matrix viene ricostruita da zero a ogni frame.
            if (t.flashTimer > 0.0f)
            {
                glm::vec2 back = -glm::vec2(towerFront(t.rotation)) * TOWER_RECOIL * cell;   // celle -> pixel
                model = glm::translate(glm::mat4(1.0f), glm::vec3(back, 0.0f)) * model;
            }
            modelShader.setMat4("model", model);
            towerModel.Draw(modelShader);
        }

        // anteprima: la rana semitrasparente sulla cella sotto il mouse, solo se lì si può piazzare.
        // Si disegna DOPO le torri opache: il blending mescola il colore del frammento con quello
        // già presente nel framebuffer, quindi ciò che sta "dietro" deve essere già stato disegnato.
        if (showPreview)
        {
            glEnable(GL_BLEND);
            // colore finale = alpha * frammento + (1 - alpha) * sfondo
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            modelShader.setFloat("alpha", PREVIEW_ALPHA);
            modelShader.setMat4("model", towerModelMatrix(hoverCol, hoverRow, previewRotation));
            towerModel.Draw(modelShader);
            glDisable(GL_BLEND);
        }
        glDisable(GL_DEPTH_TEST);

        // nemici -> dopo le torri, così passano sopra
        ourShader.use();   // si torna allo shader 2D
        glBindVertexArray(quadVAO);
        setStyle(ourShader, glm::vec3(1.0f, 0.3f, 0.3f), enemyTexture);
        for (const Enemy& e : enemies)
            if (e.alive) drawQuad(ourShader, gridModel, e.position, ENEMY_SIZE);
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
// -------------------------------------------------------------------------------
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return; //Quando si clicca

    int col, row;
    if (!screenToCell(window, col, row)) return;   // click fuori dalla griglia
    if (!canPlaceTower(col, row)) return;          // cella sul percorso o già occupata

    Tower t;            //Definizione nuova torre
    t.col = col;
    t.row = row;
    t.cooldown = 0.0f;
    t.rotation = previewRotation;   // piazzata girata come l'anteprima
    t.flashTimer = 0.0f;            // range spento finché non attacca
    towers.push_back(t); //Lista di tutte le torri
}

// key_callback: GLFW la chiama una volta per ogni pressione/rilascio di un tasto.
// A differenza di glfwGetKey in processInput (che dice se il tasto è giù in QUESTO frame),
// qui riceviamo il singolo evento GLFW_PRESS: tenendo premuto R la rana ruota una volta sola.
// -------------------------------------------------------------------------------
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (key == GLFW_KEY_R && action == GLFW_PRESS)
        previewRotation = (previewRotation + 1) % 4;   // 0 -> 1 -> 2 -> 3 -> 0
}

// canPlaceTower: true se nella cella si può mettere una torre (non sul percorso, non già occupata).
// Serve sia al click (piazzamento) sia all'anteprima (si mostra solo dove il click funzionerebbe).
// -------------------------------------------------------------------------------
bool canPlaceTower(int col, int row)
{
    //controllo di non aver messo una strega sopra al path
    for (const glm::vec2& p : pathCells)
        if ((int)std::floor(p.x) == col && (int)std::floor(p.y) == row) return false;

    for (const Tower& t : towers) //controlla se la cella è già occupata(max 1 torre)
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

// drawTowerRange: colora le TOWER_RANGE celle davanti alla torre (solo quelle dentro la griglia).
// Il quadVAO, lo stile (colore) e il blending devono essere già impostati da chi la chiama.
// -------------------------------------------------------------------------------
void drawTowerRange(Shader& shader, const glm::mat4& gridModel, int col, int row, int rotation)
{
    glm::ivec2 front = towerFront(rotation);
    for (int k = 1; k <= TOWER_RANGE; k++) {
        int c = col + front.x * k;
        int r = row + front.y * k;
        if (c < 0 || c >= GRID_COLS || r < 0 || r >= GRID_ROWS) continue;
        drawQuad(shader, gridModel, glm::vec2(c + 0.5f, r + 0.5f), 1.0f);
    }
}

// towerModelMatrix: model matrix del modello 3D della torre nella cella (col, row),
// girato di rotation quarti di giro. Usa origin e cell (layout della griglia di questo frame).
// -------------------------------------------------------------------------------
glm::mat4 towerModelMatrix(int col, int row, int rotation)
{
    float modelScale = cell * TOWER_SIZE / TOWER_MODEL_SIZE;   // unità del modello -> pixel
    // centro della cella in pixel: origine della griglia + (col + 0.5, riga + 0.5) celle
    glm::vec2 center = origin + glm::vec2(col + 0.5f, row + 0.5f) * cell;

    // si scrive translate -> scale -> rotate -> rotate -> translate: sul vertice agisce prima l'ultima, cioè:
    // 1) l'impronta del modello viene centrata nell'origine (spostamento lungo z);
    // 2) rotazione "orizzontale" di rotation * 90° attorno a Y, l'asse verticale del modello:
    //    la rana gira su se stessa restando appoggiata, come sul pavimento in Blender.
    //    Angolo NEGATIVO = senso orario visto dall'alto (regola della mano destra: con il pollice
    //    lungo +Y, che punta verso l'osservatore, un angolo positivo gira in senso antiorario);
    // 3) rotazione di +90° attorno a X: (x, y, z) -> (x, -z, y). L'alto del modello (+y)
    //    finisce verso l'osservatore (+z): guardando lungo -z vediamo la rana DALL'ALTO;
    // 4) scala uniforme da unità del modello a pixel;
    // 5) spostamento al centro della cella.
    glm::mat4 model = glm::mat4(1.0f);
    model = glm::translate(model, glm::vec3(center, 0.0f));
    model = glm::scale(model, glm::vec3(modelScale));
    model = glm::rotate(model, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    model = glm::rotate(model, glm::radians(-90.0f * rotation), glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::translate(model, glm::vec3(0.0f, 0.0f, -TOWER_MODEL_CENTER_Z));
    return model;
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

// Ogni SPAWN_INTERVAL crea un nemico sul primo waypoint che punta verso il secondo punto
// ---------------------------------------------------------------------------
void updateSpawner(float dt)
{
    if (enemiesSpawned >= TOTAL_ENEMIES) return;
    spawnTimer += dt;
    if (spawnTimer >= SPAWN_INTERVAL) {
        spawnTimer -= SPAWN_INTERVAL;
        Enemy e;                        //Definizione nuovo nemico
        e.position = waypoints[0];
        e.waypointIndex = 1;
        e.speed = ENEMY_SPEED;
        e.hp = ENEMY_HP;
        e.alive = true;
        enemies.push_back(e); //Aggiungi alla lista dei nemici
        enemiesSpawned++;
    }
}

// Metodo che sposta ogni nemico verso il suo waypoint
// ------------------------------------------------------------------------------
void updateEnemies(float dt)
{
    for (Enemy& e : enemies) {
        if (!e.alive) continue;
       
        glm::vec2 dir = waypoints[e.waypointIndex] - e.position; //calcola quanto manca ad goni nemico e ne aggiorna la posizione
        float dist = glm::length(dir);

        float step = e.speed * dt;
        if (dist <= step) {
            e.position = waypoints[e.waypointIndex];   // se è vicino al waypoint lo metto direttamenrte li 
            e.waypointIndex++; //vado avnati al waypoint successivo 
            if (e.waypointIndex >= (int)waypoints.size())
                e.alive = false;                       // fine del percorso (da aggiungere eventuale danno)
        } else {
            e.position += (dir / dist) * step;
        }
    }
}

// updateTowers: ogni torre, quando il cooldown è scaduto, colpisce il primo nemico
// vivo che si trova nel suo range, poi riparte il cooldown.
// Il range sono le TOWER_RANGE celle in fila DAVANTI alla rana (direzione data da towerFront):
// il nemico è a tiro se la sua cella è (col, row) + front * k, con k = 1 .. TOWER_RANGE.
// Se nessun nemico è a tiro il cooldown resta scaduto: la torre colpisce appena qualcuno entra.
// A ogni colpo si accende flashTimer: il render loop disegna il range finché è > 0 (lampeggio).
// ------------------------------------------------------------------------------
void updateTowers(float dt)
{
    for (Tower& t : towers) {
        t.flashTimer -= dt;
        t.cooldown -= dt;
        if (t.cooldown > 0.0f) continue;
        glm::ivec2 front = towerFront(t.rotation);
        for (Enemy& e : enemies) {
            if (!e.alive) continue;
            int col = (int)std::floor(e.position.x);   // cella in cui si trova il nemico
            int row = (int)std::floor(e.position.y);
            bool inRange = false;
            for (int k = 1; k <= TOWER_RANGE; k++)
                if (col == t.col + front.x * k && row == t.row + front.y * k)
                    inRange = true;
            if (inRange) {
                e.hp -= TOWER_DAMAGE;
                if (e.hp <= 0)
                    e.alive = false;                    // sconfitto
                t.cooldown = TOWER_FIRE_INTERVAL;
                t.flashTimer = TOWER_FLASH_TIME;        // accende il lampeggio del range
                break;                                  // un colpo alla volta
            }
        }
    }
}

// carica un'immagine (png/jpg) 
// ------------------------------------------------------------------------------
unsigned int loadTexture(const char* path)
{
    int width, height, nrChannels;
    stbi_set_flip_vertically_on_load(true);  
    unsigned char* data = stbi_load(path, &width, &height, &nrChannels, 0);
    if (!data)
    {
        return 0;
    }

    unsigned int texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // GL_NEAREST: pixel netti (adatto a immagini piccole / pixel art); GL_LINEAR le sfumerebbe
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    GLenum format = (nrChannels == 4) ? GL_RGBA : GL_RGB;   // png con trasparenza = 4 canali
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);                  // righe di qualsiasi larghezza (es. RGB dispari)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, format, GL_UNSIGNED_BYTE, data);
    stbi_image_free(data);
    return texture;
}

// PERCORSO -> CELLE
// da un waypoint al successivo, una cella alla volta (tratti orizzontali o verticali)
// ------------------------------------------------------------------------------
void makePath()
{
    for (int i = 0; i + 1 < (int)waypoints.size(); i++)
    {
        glm::vec2 c = waypoints[i];
        glm::vec2 step = glm::sign(waypoints[i + 1] - c);   // -1, 0 o +1 per asse
        while (c != waypoints[i + 1]) { pathCells.push_back(c); c += step; }
    }
    pathCells.push_back(waypoints.back());
}

// MOUSE -> CELLA
// punti finestra -> pixel framebuffer (Retina x2) -> cella. false = fuori griglia
// ------------------------------------------------------------------------------
bool screenToCell(GLFWwindow* window, int& col, int& row)
{
    double xpos, ypos;
    glfwGetCursorPos(window, &xpos, &ypos);
    int winW, winH, fbW, fbH;
    glfwGetWindowSize(window, &winW, &winH);
    glfwGetFramebufferSize(window, &fbW, &fbH);
    float px = (float)xpos * fbW / winW;
    float py = fbH - (float)ypos * fbH / winH;   // y del mouse va verso il basso -> si inverte

    // pixel -> cella: tolgo l'origine e divido per il lato
    col = (int)std::floor((px - origin.x) / cell);
    row = (int)std::floor((py - origin.y) / cell);
    return col >= 0 && col < GRID_COLS && row >= 0 && row < GRID_ROWS;
}

// STILE: colore + texture (texture 0 -> solo colore)
// ------------------------------------------------------------------------------
void setStyle(Shader& shader, glm::vec3 color, unsigned int texture)
{
    shader.setVec3("color", color);
    shader.setBool("useTexture", texture != 0);
    glBindTexture(GL_TEXTURE_2D, texture);
}

// DISEGNO QUAD: pos e size in celle (il quadVAO deve essere già bindato)
// model = gridModel * translate * scale
// ------------------------------------------------------------------------------
void drawQuad(Shader& shader, const glm::mat4& gridModel, glm::vec2 pos, float size)
{
    glm::mat4 model = gridModel;
    model = glm::translate(model, glm::vec3(pos, 0.0f));
    model = glm::scale(model, glm::vec3(size, size, 1.0f));
    shader.setMat4("model", model);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}
