#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <iostream>
#include <vector>
#include <random>
#include <cmath>
#include <string>

// Constants
// ----------------------------------
const int   WINDOW_WIDTH   = 1000;
const int   WINDOW_HEIGHT  = 800;

const float WORLD_SIZE     = 16.0f;

// Cannon (rectangle on square base)
const float CANNON_BASE_SIZE = 0.5f;
const float CANNON_BARREL_W = 0.3f;
const float CANNON_BARREL_H = 1.0f;
const float CANNON_SPEED = 5.0f;

// Wheel
int numSpokes = 4;
const float SPOKE_LENGTH = 0.5f;
const float SPOKE_THICKNESS = 0.05f;
const float WHEEL_CENTER_R = 0.1f;
float wheelRPM = 30.0f;

// Ball
const float BALL_RADIUS = 0.1f;
const float BALL_SPEED = 2.0f;
const int BALL_SEGMENTS = 16;

// Bird 
const float FISH_W = 0.8f;
const float FISH_H = 0.4f;
const float TAIL_W = 0.3f;
const float TAIL_H = 0.3f;

// Hit detection
const float HIT_THRESHOLD = 0.1f;

// Game rules
const int TOTAL_ROUNDS = 10;
const float ROUND_DURATION = 15.0f;
const int HIT_BIRD_SCORE = 10;
const int HIT_WHEEL_SCORE = -1;

const float PI = 3.14159265358979f;

// Game state
// -----------------------------------
enum GameState { 
    STATE_START, 
    STATE_PLAYING,
    STATE_GAME_OVER 
};

enum Difficulty { 
    MODE_EASY, 
    MODE_MEDIUM, 
    MODE_HARD 
};

GameState gameState = STATE_START;
Difficulty currentMode = MODE_EASY;
int currentRound = 0;
int totalScore = 0;
float roundStartTime = 0.0f;
float cannonPosX = WORLD_SIZE / 2.0f;
float wheelCenterX = 0.0f;
float wheelCenterY = 0.0f;
float birdCenterX = 0.0f;
float birdCenterY = 0.0f;
float targetMoveDir = 1.0f; // 1 for right, -1 for left (used in hard mode)
float currentWheelAngle = 0.0f;
float lastDirectionChangeTime = 0.0f;
bool birdAlive = true;
float lastFrameTime = 0.0f;
float deltaTime = 0.0f;

struct Ball { 
    float x; 
    float y;
    bool active; 
};

std::vector<Ball> balls;

std::string statusMessage = "";
float messageTimer = 0.0f;

void key_callback(GLFWwindow*, int, int, int, int);
void mouse_button_callback(GLFWwindow*, int, int, int);
void processInput(GLFWwindow*);
float randFloat(float, float);
void startNewRound();
void startGame();
void checkCollisions();
GLuint createShaderProgram();
void setModel(unsigned int modelLoc, glm::mat4 m);
void setColor(unsigned int colorLoc, float r, float g, float b);

// Shaders
// -----------------------------------------------------
const char* vertexShaderSource = "#version 330 core\n"
"layout (location = 0) in vec2 aPos;\n"
"uniform mat4 projection;\n"
"uniform mat4 model;\n"
"void main() {\n"
"    gl_Position = projection * model * vec4(aPos, 0.0, 1.0);\n"
"}\n";

const char* fragmentShaderSource = "#version 330 core\n"
"uniform vec3 ourColor;\n"
"out vec4 FragColor;\n"
"void main() {\n"
"    FragColor = vec4(ourColor, 1.0);\n"
"}\n";

float randFloat(float a, float b) {
    static std::mt19937 gen(std::random_device{}());
    std::uniform_real_distribution<float> dist(a, b);
    return dist(gen);
}

GLuint createShaderProgram() {
    int success; char infoLog[512];
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertexShaderSource, NULL);
    glCompileShader(vs);
    glGetShaderiv(vs, GL_COMPILE_STATUS, &success);
    if (!success) { glGetShaderInfoLog(vs, 512, NULL, infoLog); std::cerr << "VS ERROR:\n" << infoLog << "\n"; }

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragmentShaderSource, NULL);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &success);
    if (!success) { glGetShaderInfoLog(fs, 512, NULL, infoLog); std::cerr << "FS ERROR:\n" << infoLog << "\n"; }

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs); glAttachShader(prog, fs);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &success);
    if (!success) { glGetProgramInfoLog(prog, 512, NULL, infoLog); std::cerr << "LINK ERROR:\n" << infoLog << "\n"; }

    glDeleteShader(vs); glDeleteShader(fs);
    return prog;
}

void setModel(unsigned int modelLoc, glm::mat4 m) {
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(m));
}

void setColor(unsigned int colorLoc, float r, float g, float b) {
    glUniform3f(colorLoc, r, g, b);
}

// Game logic
// -----------
void startGame() {
    currentRound = 0;
    totalScore = 0;
    gameState = STATE_PLAYING;
    balls.clear();
    startNewRound();
}

void startNewRound() {
    currentRound++;
    if (currentRound > TOTAL_ROUNDS) { 
        gameState = STATE_GAME_OVER; 
        return; 
    }
    wheelCenterX = randFloat(2.0f, 14.0f);
    wheelCenterY = randFloat(8.0f, 11.0f);
    birdCenterX = wheelCenterX;
    birdCenterY = randFloat(13.0f, 15.0f);
    
    // Setup mode-specific variables
    if (currentMode == MODE_EASY) {
        numSpokes = 4;
        targetMoveDir = 1.0f; // Always clockwise in Easy
    } 
    else {
        // Medium and Hard both have 5 spokes
        numSpokes = 5;
        // Reset wheelRPM to default for consistency, since player can't change it here
        wheelRPM = 30.0f;
    }
    
    if (currentMode == MODE_HARD) {
        // Randomize spin direction: 1.0f for clockwise, -1.0f for counter-clockwise
        targetMoveDir = (randFloat(0, 1) > 0.5f) ? 1.0f : -1.0f;
    } 
    else {
        targetMoveDir = 1.0f; // Default clockwise
    }

    currentWheelAngle = 0.0f;
    lastDirectionChangeTime = 0.0f;

    birdAlive = true;
    roundStartTime = (float)glfwGetTime();
    balls.clear();
}

// Collision
// -------------------
float pointToSegDist(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx-ax, dy = by-ay, len2 = dx*dx+dy*dy;
    if (len2 < 1e-8f) {
        return std::sqrt((px-ax)*(px-ax)+(py-ay)*(py-ay));
    }
    float t = std::clamp(((px-ax)*dx+(py-ay)*dy)/len2, 0.0f, 1.0f);
    float cx = ax+t*dx, cy = ay+t*dy;
    return std::sqrt((px-cx)*(px-cx)+(py-cy)*(py-cy));
}

void checkCollisions() {
    float curTime = (float)glfwGetTime();

    for (auto& ball : balls) {
        if (!ball.active) continue;
        // Bird
        if (birdAlive) {
            // A simple radius check for the fish shape (approximate)
            float hitRadius = std::max(FISH_W/2, FISH_H/2);
            float d = std::sqrt((ball.x-birdCenterX)*(ball.x-birdCenterX)
                               +(ball.y-birdCenterY)*(ball.y-birdCenterY));
            if (d < hitRadius + HIT_THRESHOLD) {
                totalScore += HIT_BIRD_SCORE; birdAlive = false; ball.active = false;
                statusMessage = "HIT! +10"; messageTimer = 1.5f;
                roundStartTime = curTime - ROUND_DURATION + 1.0f;
                continue;
            }
        }
        // Hub
        float dc = std::sqrt((ball.x-wheelCenterX)*(ball.x-wheelCenterX)
                            +(ball.y-wheelCenterY)*(ball.y-wheelCenterY));
        if (dc < WHEEL_CENTER_R + HIT_THRESHOLD) {
            totalScore += HIT_WHEEL_SCORE; ball.active = false;
            statusMessage = "Wheel hit! -1"; messageTimer = 1.0f;
            continue;
        }
        // Spokes
        for (int i = 0; i < numSpokes; i++) {
            float a = currentWheelAngle + i*(2.0f*PI/numSpokes);
            float sx = wheelCenterX + SPOKE_LENGTH*std::cos(a);
            float sy = wheelCenterY + SPOKE_LENGTH*std::sin(a);
            if (pointToSegDist(ball.x, ball.y, wheelCenterX, wheelCenterY, sx, sy) < HIT_THRESHOLD) {
                totalScore += HIT_WHEEL_SCORE; ball.active = false;
                statusMessage = "Spoke hit! -1"; messageTimer = 1.0f;
                break;
            }
        }
    }
}

// Geometry
// -----------------
std::vector<float> makeCircle(float r, int seg) {
    std::vector<float> v;
    for (int i = 0; i < seg; i++) {
        float a1 = 2*PI*i/seg, a2 = 2*PI*(i+1)/seg;
        v.push_back(0); 
        v.push_back(0);
        v.push_back(r*std::cos(a1)); 
        v.push_back(r*std::sin(a1));
        v.push_back(r*std::cos(a2)); 
        v.push_back(r*std::sin(a2));
    }
    return v;
}
std::vector<float> makeQuad(float w, float h) {
    float hw=w/2, hh=h/2;
    return { -hw,-hh, hw,-hh, hw,hh, -hw,-hh, hw,hh, -hw,hh };
}
std::vector<float> makeSpoke() {
    float hw = SPOKE_THICKNESS/2;
    return { 0,-hw, SPOKE_LENGTH,-hw, SPOKE_LENGTH,hw, 0,-hw, SPOKE_LENGTH,hw, 0,hw };
}
// Bird shape: Body is a horizontal kite
std::vector<float> makeKite(float w, float h) {
    float hw = w/2, hh = h/2;
    return {
        // Left triangle
        -hw, 0, 
        0, hh, 
        0, -hh,
        // Right triangle
        hw, 0, 
        0, hh, 
        0, -hh
    };
}

// Bird tail: Triangle pointing left
std::vector<float> makeTail(float w, float h) {
    float hh = h/2;
    return {
        0, 0,   
        -w, hh,   
        -w, -hh
    };
}

// Mesh helper
// -----------
struct Mesh { 
    GLuint VAO;
    GLuint VBO; 
    int count; 
};

Mesh createMesh(const std::vector<float>& v) {
    Mesh m; 
    m.count = (int)v.size()/2;
    glGenVertexArrays(1,&m.VAO); glGenBuffers(1,&m.VBO);
    glBindVertexArray(m.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
    glBufferData(GL_ARRAY_BUFFER, v.size()*sizeof(float), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(float),(void*)0);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER,0); glBindVertexArray(0);
    return m;
}
void deleteMesh(Mesh& m) { 
    glDeleteVertexArrays(1,&m.VAO); 
    glDeleteBuffers(1,&m.VBO); 
}

void drawMesh(const Mesh& m) { 
    glBindVertexArray(m.VAO); 
    glDrawArrays(GL_TRIANGLES,0,m.count); 
}

// Callbacks
// ----------
void key_callback(GLFWwindow* window, int key, int, int action, int) {
    if (action == GLFW_PRESS) {
        if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_SPACE) &&
            (gameState == STATE_START || gameState == STATE_GAME_OVER)) {
            startGame();
        }
        if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, true);
    }
}

void mouse_button_callback(GLFWwindow*, int button, int action, int) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && gameState == STATE_PLAYING) {
        Ball b; b.x = cannonPosX; b.y = CANNON_BASE_SIZE + CANNON_BARREL_H; b.active = true;
        balls.push_back(b);
    }
}

void processInput(GLFWwindow* window) {
    if (gameState != STATE_PLAYING) return;
    if (glfwGetKey(window,GLFW_KEY_A)==GLFW_PRESS || glfwGetKey(window,GLFW_KEY_LEFT)==GLFW_PRESS) {
        cannonPosX -= CANNON_SPEED * deltaTime;
    }
    if (glfwGetKey(window,GLFW_KEY_D)==GLFW_PRESS || glfwGetKey(window,GLFW_KEY_RIGHT)==GLFW_PRESS) {
        cannonPosX += CANNON_SPEED * deltaTime;
    }
    if (cannonPosX < CANNON_BASE_SIZE / 2.0f) {
        cannonPosX = CANNON_BASE_SIZE / 2.0f;
    } 
    else if (cannonPosX > WORLD_SIZE - CANNON_BASE_SIZE / 2.0f) {
        cannonPosX = WORLD_SIZE - CANNON_BASE_SIZE / 2.0f;
    }
    
    // RPM controls only available in Easy mode
    if (currentMode == MODE_EASY) {
        if (glfwGetKey(window,GLFW_KEY_UP)==GLFW_PRESS) {
            wheelRPM += 30.0f*deltaTime;
        }
        if (glfwGetKey(window,GLFW_KEY_DOWN)==GLFW_PRESS) {
            wheelRPM -= 30.0f*deltaTime;
        }
        if (wheelRPM < 5.0f) {
            wheelRPM = 5.0f;
        } 
        else if (wheelRPM > 120.0f) {
            wheelRPM = 120.0f;
        }
    }
}


int main() {
    if (!glfwInit()) { 
        std::cerr << "GLFW init failed\n"; 
        return -1; 
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "The Test of Arjuna", NULL, NULL);
    if (!window) { 
        std::cerr << "Window failed\n"; 
        glfwTerminate(); 
        return -1; 
    }

    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "GLAD init failed\n"; 
        glfwTerminate(); 
        return -1;
    }

    // Enable blending for semi-transparent ImGui HUD overlay
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // ImGui Setup
    // -----------
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); 
    (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Make ImGui style look retro/clean
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.WindowPadding = ImVec2(12, 8);
    style.ItemSpacing = ImVec2(16, 4);

    // Dark colors – semi-transparent for in-game HUD overlay
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.65f);
    colors[ImGuiCol_Text] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);

    // Shader
    // ------
    GLuint shader = createShaderProgram();
    glm::mat4 projection = glm::ortho(0.0f, WORLD_SIZE, 0.0f, WORLD_SIZE, -1.0f, 1.0f);

    // Meshes
    // ------
    Mesh cannonBase = createMesh(makeQuad(CANNON_BASE_SIZE, CANNON_BASE_SIZE));
    Mesh cannonBarrel = createMesh(makeQuad(CANNON_BARREL_W, CANNON_BARREL_H));
    Mesh ballMesh = createMesh(makeCircle(BALL_RADIUS, BALL_SEGMENTS));
    Mesh spokeMesh = createMesh(makeSpoke());
    Mesh hubMesh = createMesh(makeCircle(WHEEL_CENTER_R, 12));
    Mesh birdBody = createMesh(makeKite(FISH_W, FISH_H));
    Mesh tailMesh = createMesh(makeTail(TAIL_W, TAIL_H));

    std::vector<float> xV = {
        -0.3f,-0.3f, 0.3f,0.3f, 0.3f,0.25f, -0.3f,-0.3f, 0.3f,0.25f, -0.3f,-0.25f,
        -0.3f,0.3f, 0.3f,-0.3f, 0.3f,-0.25f, -0.3f,0.3f, 0.3f,-0.25f, -0.3f,0.25f,
    };

    Mesh xMesh = createMesh(xV);
    Mesh borderH = createMesh(makeQuad(WORLD_SIZE, 0.04f));
    Mesh borderV = createMesh(makeQuad(0.04f, WORLD_SIZE));

    unsigned int projLoc = glGetUniformLocation(shader, "projection");
    unsigned int modelLoc = glGetUniformLocation(shader, "model");
    unsigned int colorLoc = glGetUniformLocation(shader, "ourColor");

    // Render loop
    // -----------
    while (!glfwWindowShouldClose(window)) {
        float currentTime = (float)glfwGetTime();
        deltaTime = currentTime - lastFrameTime;
        lastFrameTime = currentTime;

        glfwPollEvents();
        processInput(window);

        // Game logic
        if (gameState == STATE_PLAYING) {
            float elapsed = currentTime - roundStartTime;

            // Increment angle smoothly based on current RPM and direction
            currentWheelAngle += (wheelRPM/60.0f) * 2.0f * PI * targetMoveDir * deltaTime;

            // Hard mode: flip direction every 5 seconds
            if (currentMode == MODE_HARD) {
                if (elapsed - lastDirectionChangeTime >= 5.0f) {
                    targetMoveDir = (randFloat(0, 1) > 0.5f) ? 1.0f : -1.0f;
                    lastDirectionChangeTime += 5.0f;
                }
            }

            for (auto& b : balls) {
                if (b.active) { b.y += BALL_SPEED*deltaTime; if (b.y > WORLD_SIZE+1) b.active = false; }
            }
            checkCollisions();
            if (elapsed >= ROUND_DURATION) startNewRound();
            if (messageTimer > 0) messageTimer -= deltaTime;
        }

        // ---- Get framebuffer size for retina scaling ----
        int fbW, fbH;
        glfwGetFramebufferSize(window, &fbW, &fbH);

        // ---- Clear entire window black ----
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // ---- ImGui new frame ----
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // START SCREEN 
        // -------------
        if (gameState == STATE_START) {
            // Full-window ImGui overlay, black background, centered text
            ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2((float)WINDOW_WIDTH, (float)WINDOW_HEIGHT), ImGuiCond_Always);
            ImGui::Begin("##StartScreen", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse);

            ImGui::Dummy(ImVec2(0, 120));

            // Title
            float titleW;
            {
                ImGui::SetWindowFontScale(2.8f);
                const char* title = "THE TEST OF ARJUNA";
                titleW = ImGui::CalcTextSize(title).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - titleW) / 2.0f);
                ImGui::TextColored(ImVec4(0.92f, 0.61f, 0.15f, 1.0f), "%s", title);
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 30));

            // Subtitle
            {
                ImGui::SetWindowFontScale(1.2f);
                const char* sub = "- Draupadi Svayamvara -";
                float sw = ImGui::CalcTextSize(sub).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - sw) / 2.0f);
                ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", sub);
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 60));

            // Decorative separator
            {
                const char* sep = "- - - - - - - - - - - - - -";
                float sw = ImGui::CalcTextSize(sep).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - sw) / 2.0f);
                ImGui::TextColored(ImVec4(0.4f, 0.4f, 0.4f, 1.0f), "%s", sep);
            }

            ImGui::Dummy(ImVec2(0, 30));

            // Select Difficulty
            {
                ImGui::SetCursorPosX(220);
                ImGui::SetWindowFontScale(1.1f);
                ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "SELECT DIFFICULTY");
                ImGui::SetWindowFontScale(1.0f);
            }
            ImGui::Dummy(ImVec2(0, 10));
            
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(20, 0));
            float buttonsTotalWidth = 300.0f; // approx inner width
            ImGui::SetCursorPosX((WINDOW_WIDTH - buttonsTotalWidth) / 2.0f);
            
            // Highlight selected difficulty
            auto diffColor = [&](Difficulty d) { 
                return currentMode == d ? ImVec4(0.3f,0.8f,0.3f,1) : ImVec4(0.3f,0.3f,0.3f,1); 
            };
            
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_EASY));
            if (ImGui::Button("EASY", ImVec2(80, 30))) {
                currentMode = MODE_EASY;
            }
            ImGui::PopStyleColor();
            
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_MEDIUM));
            if (ImGui::Button("MEDIUM", ImVec2(80, 30))) {
                currentMode = MODE_MEDIUM;
            }
            ImGui::PopStyleColor();
            
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_HARD));
            if (ImGui::Button("HARD", ImVec2(80, 30))) {
                currentMode = MODE_HARD;
            }
            ImGui::PopStyleColor();
            
            ImGui::PopStyleVar(2);

            ImGui::Dummy(ImVec2(0, 40));

            // Static "PRESS ENTER"
            {
                ImGui::SetWindowFontScale(1.5f);
                const char* prompt = "PRESS  ENTER  TO  START";
                float pw = ImGui::CalcTextSize(prompt).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - pw) / 2.0f);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", prompt);
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 40));

            // Controls info
            {
                ImGui::SetCursorPosX(220);
                ImGui::SetWindowFontScale(1.1f);
                ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "CONTROLS");
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 8));
            auto centeredBullet = [&](const char* text) {
                ImGui::SetCursorPosX(240);
                ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", text);
            };
            centeredBullet("A / D  or  Arrow Keys  -  Move Cannon");
            centeredBullet("Left Click             -  Shoot Ball");
            centeredBullet("Up / Down              -  Wheel Speed");
            centeredBullet("ESC                    -  Quit");

            ImGui::Dummy(ImVec2(0, 30));
            {
                ImGui::SetCursorPosX(220);
                ImGui::SetWindowFontScale(1.1f);
                ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "RULES");
                ImGui::SetWindowFontScale(1.0f);
            }
            ImGui::Dummy(ImVec2(0, 8));
            centeredBullet("Hit the bird:   +10 points");
            centeredBullet("Hit the wheel:   -1 point");
            centeredBullet("10 rounds, 15 seconds each");

            ImGui::End();
        }
        // GAME OVER SCREEN 
        // ----------------
        else if (gameState == STATE_GAME_OVER) {
            ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2((float)WINDOW_WIDTH, (float)WINDOW_HEIGHT), ImGuiCond_Always);
            ImGui::Begin("##GameOver", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse);

            ImGui::Dummy(ImVec2(0, 150));

            // GAME OVER
            {
                ImGui::SetWindowFontScale(3.0f);
                const char* go = "GAME  OVER";
                float w = ImGui::CalcTextSize(go).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - w) / 2.0f);
                ImGui::TextColored(ImVec4(0.9f, 0.2f, 0.2f, 1.0f), "%s", go);
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 40));

            // Decorative line
            {
                const char* sep = "= = = = = = = = = = = =";
                float sw = ImGui::CalcTextSize(sep).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - sw) / 2.0f);
                ImGui::TextColored(ImVec4(0.4f, 0.4f, 0.4f, 1.0f), "%s", sep);
            }

            ImGui::Dummy(ImVec2(0, 40));

            // Final score
            {
                ImGui::SetWindowFontScale(2.0f);
                char buf[64];
                snprintf(buf, sizeof(buf), "FINAL  SCORE :  %d", totalScore);
                float w = ImGui::CalcTextSize(buf).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - w) / 2.0f);
                if (totalScore >= 50)
                    ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.0f, 1.0f), "%s", buf); // gold
                else if (totalScore >= 20)
                    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.5f, 1.0f), "%s", buf); // green
                else
                    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", buf); // white
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::Dummy(ImVec2(0, 40));

            // Select Difficulty
            {
                ImGui::SetCursorPosX(220);
                ImGui::SetWindowFontScale(1.1f);
                ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "SELECT DIFFICULTY");
                ImGui::SetWindowFontScale(1.0f);
            }
            ImGui::Dummy(ImVec2(0, 10));
            
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(20, 0));
            float buttonsTotalWidth = 300.0f; // approx inner width
            ImGui::SetCursorPosX((WINDOW_WIDTH - buttonsTotalWidth) / 2.0f);
            
            // Highlight selected difficulty
            auto diffColor = [&](Difficulty d) { return currentMode == d ? ImVec4(0.3f,0.8f,0.3f,1) : ImVec4(0.3f,0.3f,0.3f,1); };
            
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_EASY));
            if (ImGui::Button("EASY", ImVec2(80, 30))) {
                currentMode = MODE_EASY;
            }
            ImGui::PopStyleColor();
            
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_MEDIUM));
            if (ImGui::Button("MEDIUM", ImVec2(80, 30))) {
                currentMode = MODE_MEDIUM;
            }
            ImGui::PopStyleColor();
            
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, diffColor(MODE_HARD));
            if (ImGui::Button("HARD", ImVec2(80, 30))) {
                currentMode = MODE_HARD;
            }
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);
            ImGui::Dummy(ImVec2(0, 40));

            // Prompt
            {
                ImGui::SetWindowFontScale(1.3f);
                const char* prompt = "PRESS  ENTER  TO  PLAY  AGAIN";
                float pw = ImGui::CalcTextSize(prompt).x;
                ImGui::SetCursorPosX((WINDOW_WIDTH - pw) / 2.0f);
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", prompt);
                ImGui::SetWindowFontScale(1.0f);
            }

            ImGui::End();
        }

        // PLAYING – game viewport fills window, HUD overlaid on top
        // ---------------------------------------------------------
        else if (gameState == STATE_PLAYING) {
            float elapsed = currentTime - roundStartTime;
            float timeLeft = std::max(0.0f, ROUND_DURATION - elapsed);

            // ---- Game viewport fills the left 800x800 square ----
            // fbH corresponds to the logical height of 800, so width=fbH makes it a square
            glViewport(0, 0, fbH, fbH);
            glClearColor(0.05f, 0.05f, 0.15f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            glUseProgram(shader);
            glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(projection));

            glm::mat4 m;

            // Cannon base (square)
            m = glm::translate(glm::mat4(1.0f), glm::vec3(cannonPosX, CANNON_BASE_SIZE/2, 0));
            setModel(modelLoc, m); 
            setColor(colorLoc, 0.35f, 0.35f, 0.45f);
            drawMesh(cannonBase);

            // Cannon barrel (rectangle)
            m = glm::translate(glm::mat4(1.0f), glm::vec3(cannonPosX, CANNON_BASE_SIZE+CANNON_BARREL_H/2, 0));
            setModel(modelLoc, m); 
            setColor(colorLoc, 0.25f, 0.25f, 0.35f);
            drawMesh(cannonBarrel);

            // Wheel spokes
            for (int i = 0; i < numSpokes; i++) {
                float a = currentWheelAngle + i*(2.0f*PI/numSpokes);
                m = glm::translate(glm::mat4(1.0f), glm::vec3(wheelCenterX, wheelCenterY, 0));
                m = glm::rotate(m, a, glm::vec3(0,0,1));
                setModel(modelLoc, m); 
                setColor(colorLoc, 0.8f, 0.6f, 0.2f);
                drawMesh(spokeMesh);
            }

            // Hub
            m = glm::translate(glm::mat4(1.0f), glm::vec3(wheelCenterX, wheelCenterY, 0));
            setModel(modelLoc, m); 
            setColor(colorLoc, 0.9f, 0.7f, 0.3f);
            drawMesh(hubMesh);

            // Fish-shaped bird
            if (birdAlive) {
                // Direction facing: kite tail to the left, head to the right (-X + w/2)
                
                // Tail
                m = glm::translate(glm::mat4(1.0f), glm::vec3(birdCenterX - FISH_W/2, birdCenterY, 0));
                setModel(modelLoc, m); 
                setColor(colorLoc, 0.7f, 0.15f, 0.1f);
                drawMesh(tailMesh);
                
                // Body (Kite)
                m = glm::translate(glm::mat4(1.0f), glm::vec3(birdCenterX, birdCenterY, 0));
                setModel(modelLoc, m); 
                setColor(colorLoc, 0.9f, 0.3f, 0.2f);
                drawMesh(birdBody);

            } else {
                m = glm::translate(glm::mat4(1.0f), glm::vec3(birdCenterX, birdCenterY, 0));
                setModel(modelLoc, m); 
                setColor(colorLoc, 1.0f, 0.2f, 0.2f);
                drawMesh(xMesh);
            }

            // Balls
            for (auto& b : balls) {
                if (!b.active) continue;
                m = glm::translate(glm::mat4(1.0f), glm::vec3(b.x, b.y, 0));
                setModel(modelLoc, m); 
                setColor(colorLoc, 1.0f, 1.0f, 0.6f);
                drawMesh(ballMesh);
            }

            // World borders
            m = glm::translate(glm::mat4(1.0f), glm::vec3(WORLD_SIZE/2, 0, 0));
            setModel(modelLoc, m);
            setColor(colorLoc, 0.3f, 0.3f, 0.5f);
            drawMesh(borderH);
            m = glm::translate(glm::mat4(1.0f), glm::vec3(WORLD_SIZE/2, WORLD_SIZE, 0));
            setModel(modelLoc, m); 
            drawMesh(borderH);
            m = glm::translate(glm::mat4(1.0f), glm::vec3(0, WORLD_SIZE/2, 0));
            setModel(modelLoc, m); 
            drawMesh(borderV);
            m = glm::translate(glm::mat4(1.0f), glm::vec3(WORLD_SIZE, WORLD_SIZE/2, 0));
            setModel(modelLoc, m); 
            drawMesh(borderV);

            // ---- ImGui HUD overlay (Right side panel) ----
            ImGui::SetNextWindowPos(ImVec2(800, 0), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(200, 800), ImGuiCond_Always);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.05f, 0.08f, 1.0f)); // Dark background
            ImGui::Begin("##HUD", nullptr,
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus |
                ImGuiWindowFlags_NoInputs);

            auto hudLabel = [&](const char* label) {
                ImGui::SetWindowFontScale(0.85f);
                float lw = ImGui::CalcTextSize(label).x;
                ImGui::SetCursorPosX((200 - lw) / 2.0f);
                ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", label);
            };
            auto hudValue = [&](const char* text, ImVec4 color = ImVec4(1,1,1,1)) {
                ImGui::SetWindowFontScale(1.8f);
                float tw = ImGui::CalcTextSize(text).x;
                ImGui::SetCursorPosX((200 - tw) / 2.0f);
                ImGui::TextColored(color, "%s", text);
            };

            ImGui::Dummy(ImVec2(0, 60));

            char buf[32];

            // SCORE
            hudLabel("SCORE");
            snprintf(buf, sizeof(buf), "%06d", totalScore < 0 ? totalScore : totalScore);
            hudValue(buf, totalScore >= 0 ? ImVec4(1,1,1,1) : ImVec4(1,0.4f,0.4f,1));

            ImGui::Dummy(ImVec2(0, 40));

            // ROUND
            hudLabel("ROUND");
            snprintf(buf, sizeof(buf), "%d/%d", currentRound, TOTAL_ROUNDS);
            hudValue(buf);

            ImGui::Dummy(ImVec2(0, 40));

            // TIME
            hudLabel("TIME");
            snprintf(buf, sizeof(buf), "%04.1f", timeLeft);
            hudValue(buf);

            ImGui::Dummy(ImVec2(0, 40));

            // SPEED
            hudLabel("SPEED");
            snprintf(buf, sizeof(buf), "%.0f", wheelRPM);
            hudValue(buf);

            ImGui::Dummy(ImVec2(0, 60));

            // STATUS
            if (messageTimer > 0) {
                ImGui::SetWindowFontScale(1.2f);
                float sw = ImGui::CalcTextSize(statusMessage.c_str()).x;
                ImGui::SetCursorPosX((200 - sw) / 2.0f);
                if (statusMessage.find("+10") != std::string::npos) {
                    ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "%s", statusMessage.c_str());
                }
                else {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "%s", statusMessage.c_str());
                }
            }

            ImGui::SetWindowFontScale(1.0f);
            ImGui::End();
            ImGui::PopStyleColor();
        }

        // ---- Render ImGui over everything ----
        glViewport(0, 0, fbW, fbH);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    deleteMesh(cannonBase); deleteMesh(cannonBarrel);
    deleteMesh(ballMesh);   deleteMesh(spokeMesh);
    deleteMesh(hubMesh);    deleteMesh(birdBody);
    deleteMesh(tailMesh);   deleteMesh(xMesh);      
    deleteMesh(borderH);    deleteMesh(borderV);

    glDeleteProgram(shader);
    glfwTerminate();
    return 0;
}
