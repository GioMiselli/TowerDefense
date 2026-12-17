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
#include <string>
#include <vector>

//Definizione funzioni
void processInput(GLFWwindow* window);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);
bool canPlaceTower(int col, int row);
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle);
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
int  enemiesRemaining();
void updateGameState();
float textWidth(const std::string& text, float pixel);
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color);
void drawBanner(Shader& shader, const std::string& text, int fbW, int fbH, float pixel, glm::vec3 color);

// settings
// Dimensioni della griglia variabili 
const int   GRID_ROWS = 8;
const int   GRID_COLS = 12;
const float MARGIN = 40.0f;     // spazio libero attorno alla griglia

// HUD (scritte a schermo). Il testo è fatto di quadratini ("pixel" del font, vedi FONT più sotto).
// La dimensione di un pixel del font dipende dall'altezza del framebuffer: così le scritte
// scalano con la finestra e su Retina (framebuffer doppio) restano della stessa grandezza apparente.
const float HUD_PIXEL_RATIO  = 1.0f / 180.0f;  // pixel del font = fbH / 180
const float HUD_BAR_PIXELS   = 11.0f;          // fascia in alto riservata al contatore: 7 di lettera + 2 sopra + 2 sotto
const float BANNER_SCALE     = 2.5f;           // le scritte al centro sono 2.5 volte più grandi del contatore
const float WAVE_BANNER_TIME = 2.0f;           // secondi in cui resta "INIZIO ONDATA" (poi partono i nemici)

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

const int   TOTAL_ENEMIES  = 50;     //Numero di nemici da spawnare nel round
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

// STATO DELLA PARTITA
// ---------------------------------------------------------------
// La partita è in corso finché non si vince (tutti i nemici sconfitti) o si perde
// (sono arrivati alla fine del percorso troppi nemici: la base finisce le vite).
enum GameState { PLAYING, VICTORY, DEFEAT };
GameState gameState = PLAYING;

const int BASE_LIVES = 10;                    // nemici che possono arrivare in fondo prima della sconfitta
int   lives = BASE_LIVES;
float waveBannerTimer = WAVE_BANNER_TIME;     // > 0: si vede "INIZIO ONDATA" e lo spawner aspetta

// TORRI: una per cella si piazzano con click 
// ---------------------------------------------------------------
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
const float TOWER_SIZE          = 1.0f;  // lato del quadratino, in celle

// Modello 3D della torre (rana + cappello, esportato da Blender).
// Ingombro letto dal .obj: x in [-1.34, 1.34], z in [-2.29, 1.02] (y è l'altezza, verso l'alto).
// Visto DALL'ALTO l'impronta è x (larghezza ~2.7) per z (lunghezza ~3.3): la scaliamo di
// TOWER_SIZE / 3.3 così il lato più lungo riempie la cella, e la centriamo (centro in z = -0.635).
const float TOWER_MODEL_SIZE     = 3.3f;    // lato più lungo dell'impronta vista dall'alto (unità del modello)
const float TOWER_MODEL_CENTER_Z = -0.635f; // centro dell'impronta lungo z (unità del modello)
const float TOWER_MODEL_CENTER_Y = 0.5f;    // mezza altezza della rana (y in [-0.16, 1.16]): perno del backflip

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
            updateGameState();   // controlla se la partita è vinta o persa
        }

        // --- Dimensione reale in pixel (su Retina è il doppio della finestra) ---
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        glViewport(0, 0, fbW, fbH);  // NDC -> pixel: ultimo passo della trasformazione

        // --- HUD: dimensione di un "pixel" del font e fascia in alto riservata al testo ---
        float hudPixel = fbH * HUD_PIXEL_RATIO;
        float hudBarH  = HUD_BAR_PIXELS * hudPixel;   // la griglia non entra in questa fascia

        // --- Lato della cella: la griglia deve stare tutta nello spazio disponibile (sotto la fascia HUD) ---
        cell = std::min((fbW - 2.0f * MARGIN) / GRID_COLS,
                              (fbH - hudBarH - 2.0f * MARGIN) / GRID_ROWS);
        cell = std::max(cell, 1.0f);
        float gridW = cell * GRID_COLS;
        float gridH = cell * GRID_ROWS;
        // angolo in basso a sinistra: centrata in orizzontale, e in verticale nello spazio SOTTO la fascia HUD
        origin = glm::vec2((fbW - gridW) * 0.5f, (fbH - hudBarH - gridH) * 0.5f);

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
        bool showPreview = gameState == PLAYING        // a partita finita non si piazza più nulla
                           && screenToCell(window, hoverCol, hoverRow) && canPlaceTower(hoverCol, hoverRow);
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
            // animazione di attacco (backflip): il giro completo è diviso in TOWER_FLIP_POSES + 1 parti
            // (360 / 5 = 72°). Durante il flip si mostra una posa alla volta, scelta in base a quanto
            // tempo è passato: 72°, 144°, 216°, 288°. Finito il tempo l'angolo torna a 0 e la rana
            // è di nuovo nella posizione di partenza (la model matrix si ricostruisce a ogni frame).
            float flipAngle = 0.0f;
            if (t.flipTimer > 0.0f)
            {
                float progress = 1.0f - t.flipTimer / TOWER_FLIP_TIME;    // 0 = inizio, 1 = fine
                int pose = (int)(progress * TOWER_FLIP_POSES) + 1;        // 1 .. TOWER_FLIP_POSES
                flipAngle = pose * 360.0f / (TOWER_FLIP_POSES + 1);
            }
            modelShader.setMat4("model", towerModelMatrix(t.col, t.row, t.rotation, flipAngle));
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
            modelShader.setMat4("model", towerModelMatrix(hoverCol, hoverRow, previewRotation, 0.0f));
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

        // HUD (testo) -> per ultimo, così sta sopra a tutto. Usa lo stesso shader 2D e lo stesso quadVAO:
        // ogni lettera è una manciata di quadratini colorati (vedi drawText).
        // ---------------------------------------------------------------
        // contatore in alto a destra, allineato al margine destro: x = fbW - MARGIN - larghezza della scritta
        std::string counter = "NEMICI: " + std::to_string(enemiesRemaining());
        glm::vec2 counterPos(fbW - MARGIN - textWidth(counter, hudPixel), fbH - 9.0f * hudPixel);
        drawText(ourShader, counter, counterPos, hudPixel, glm::vec3(1.0f));
        // vite della base in alto a sinistra: senza, la sconfitta arriverebbe "a sorpresa"
        std::string livesText = "VITE: " + std::to_string(lives);
        drawText(ourShader, livesText, glm::vec2(MARGIN, fbH - 9.0f * hudPixel), hudPixel, glm::vec3(1.0f));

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
    if (gameState != PLAYING) return;              // partita finita: niente più torri

    int col, row;
    if (!screenToCell(window, col, row)) return;   // click fuori dalla griglia
    if (!canPlaceTower(col, row)) return;          // cella sul percorso o già occupata

    Tower t;            //Definizione nuova torre
    t.col = col;
    t.row = row;
    t.cooldown = 0.0f;
    t.rotation = previewRotation;   // piazzata girata come l'anteprima
    t.flashTimer = 0.0f;            // range spento finché non attacca
    t.flipTimer = 0.0f;             // ferma finché non attacca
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
// girato di rotation quarti di giro e ribaltato all'indietro di flipAngle gradi (backflip, 0 = fermo).
// Usa origin e cell (layout della griglia di questo frame).
// -------------------------------------------------------------------------------
glm::mat4 towerModelMatrix(int col, int row, int rotation, float flipAngle)
{
    float modelScale = cell * TOWER_SIZE / TOWER_MODEL_SIZE;   // unità del modello -> pixel
    // centro della cella in pixel: origine della griglia + (col + 0.5, riga + 0.5) celle
    glm::vec2 center = origin + glm::vec2(col + 0.5f, row + 0.5f) * cell;

    // le trasformazioni si scrivono dalla più esterna alla più interna: sul vertice agisce prima l'ultima, cioè:
    // 1) l'impronta del modello viene centrata nell'origine (spostamento lungo z);
    // 1b) backflip: rotazione di flipAngle attorno all'asse X del modello (l'asse "fianco-fianco" della rana).
    //    Per ruotare attorno al centro della rana e non ai suoi piedi si usa il perno:
    //    translate(+centro) * rotate * translate(-centro): porta il centro nell'origine, ruota, lo riporta.
    //    Angolo positivo attorno a +X: la testa (z negativa) sale e va verso la coda -> salto all'indietro;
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
    model = glm::translate(model, glm::vec3(0.0f, TOWER_MODEL_CENTER_Y, 0.0f));             // perno: riporta il centro
    model = glm::rotate(model, glm::radians(flipAngle), glm::vec3(1.0f, 0.0f, 0.0f));       // backflip
    model = glm::translate(model, glm::vec3(0.0f, -TOWER_MODEL_CENTER_Y, 0.0f));            // perno: centro nell'origine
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
            if (e.waypointIndex >= (int)waypoints.size()) {
                e.alive = false;                       // fine del percorso: il nemico sparisce...
                lives--;                               // ...e la base perde una vita
            }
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
        t.flipTimer -= dt;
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
                t.flipTimer = TOWER_FLIP_TIME;          // fa partire il backflip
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

// ==============================================================================
// STATO DELLA PARTITA
// ==============================================================================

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
    else if (enemiesRemaining() == 0)
        gameState = VICTORY;
}

// ==============================================================================
// TESTO A SCHERMO (font bitmap 5x7)
// ==============================================================================
// Niente librerie di testo né texture: ogni carattere è una griglia di 5 colonne x 7 righe,
// scritta qui sotto come 7 stringhe ('#' = pixel acceso, '.' = spento), dalla riga in ALTO.
// Per disegnare un carattere si disegna un quadratino (il quadVAO di sempre) per ogni '#'.
// Sono necessari pochi quad per lettera (circa 15): con poche scritte a schermo va benissimo.
// Ci sono solo i caratteri che servono al gioco; un carattere mancante viene lasciato vuoto (come lo spazio).
// ------------------------------------------------------------------------------
const int GLYPH_W = 5;        // colonne di un carattere
const int GLYPH_H = 7;        // righe di un carattere
const int GLYPH_ADVANCE = 6;  // spostamento verso destra tra un carattere e il successivo: 5 + 1 di spazio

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
    { 'I', { ".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###." } },
    { 'M', { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" } },
    { 'N', { "#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#" } },
    { 'O', { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'R', { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" } },
    { 'S', { ".####", "#....", "#....", ".###.", "....#", "....#", "####." } },
    { 'T', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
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
// Lo shader 2D deve essere attivo e il quadVAO bindato (come per i nemici).
//
// Trucco: costruiamo una model matrix "spazio testo" esattamente come gridModel per la griglia:
// 1 unità = 1 pixel del font, origine nell'angolo in basso a sinistra della scritta.
// Così ogni pixel acceso si disegna con drawQuad, passando il suo centro (colonna + 0.5, riga + 0.5).
// ------------------------------------------------------------------------------
void drawText(Shader& shader, const std::string& text, glm::vec2 pos, float pixel, glm::vec3 color)
{
    setStyle(shader, color, 0);   // colore pieno, nessuna texture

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
                    drawQuad(shader, textModel, glm::vec2(x0 + c + 0.5f, y + 0.5f), 1.0f);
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

    // stessa trasparenza a "colore costante" usata per il range delle torri
    glEnable(GL_BLEND);
    glBlendColor(0.0f, 0.0f, 0.0f, 0.6f);                         // 0.6 = quanto copre la fascia
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    setStyle(shader, glm::vec3(0.0f), 0);                         // nero
    shader.setMat4("model", band);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisable(GL_BLEND);

    // testo centrato: angolo in basso a sinistra = centro dello schermo - metà larghezza / metà altezza
    glm::vec2 pos(fbW * 0.5f - textWidth(text, pixel) * 0.5f,
                  fbH * 0.5f - GLYPH_H * pixel * 0.5f);
    drawText(shader, text, pos, pixel, color);
}
