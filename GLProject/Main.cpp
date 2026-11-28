#define WINDOW_WIDTH 1000
#define WINDOW_HEIGHT 750
#define LECTURE_TITLE "adam&ahmed"

#include "libs/glad_loader_docs.h"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace std;
using namespace glm;

const float SPEED_SCALE  = 1.0f;
const float SPEED_FREQ   = 1.0f;
const float SPEED_OFFSET = 1.0f;
const float SPEED_AMP    = 1.0f;

const float START_SPEED  = 5.0f;
const float MAX_SPEED    = 30.0f;
float maxReachedSpeed    = START_SPEED;

float getPlayerVelocity(float t) {
  float rawSpeed = SPEED_SCALE * t * (SPEED_OFFSET + SPEED_AMP * sin(SPEED_FREQ * t));
  if (rawSpeed > maxReachedSpeed) {
    maxReachedSpeed = rawSpeed;
  }
  if (maxReachedSpeed > MAX_SPEED) {
    return MAX_SPEED;
  }
  return maxReachedSpeed;
}

int currentWidth = WINDOW_WIDTH;
int currentHeight = WINDOW_HEIGHT;

float yawOffset = 0.0f;
float pitchOffset = 0.0f;
float maxYaw = 25.0f;
float maxPitch = 15.0f;
bool firstMouse = true;
double lastMouseX = WINDOW_WIDTH / 2.0;
double lastMouseY = WINDOW_HEIGHT / 2.0;
bool gameOver = false;

const char *VERTEX_SHADER =
    "#version 330 core\n"
    "layout (location = 0) in vec3 aPos;\n"
    "layout (location = 1) in vec3 aNormal;\n"
    "layout (location = 2) in vec2 aTexCoord;\n"
    "uniform mat4 model;\n"
    "uniform mat4 view;\n"
    "uniform mat4 projection;\n"
    "uniform int isOverlay;\n"
    "out vec3 FragNormal;\n"
    "out vec2 TexCoord;\n"
    "void main() {\n"
    "  if (isOverlay == 1) {\n"
    "    gl_Position = vec4(aPos.xy, 0.0, 1.0);\n"
    "  } else {\n"
    "    gl_Position = projection * view * model * vec4(aPos, 1.0);\n"
    "  }\n"
    "  FragNormal = mat3(transpose(inverse(model))) * aNormal;\n"
    "  TexCoord = aTexCoord;\n"
    "}\n";

const char *FRAGMENT_SHADER =
    "#version 330 core\n"
    "in vec3 FragNormal;\n"
    "in vec2 TexCoord;\n"
    "out vec4 FragColor;\n"
    "uniform vec3 objectColor;\n"
    "uniform vec3 lightDir;\n"
    "uniform sampler2D texSampler;\n"
    "uniform int useTexture;\n"
    "uniform int isOverlay;\n"
    "uniform float alpha;\n"
    "void main() {\n"
    "  if (isOverlay == 1) {\n"
    "    FragColor = vec4(objectColor, alpha);\n"
    "    return;\n"
    "  }\n"
    "  vec3 norm = normalize(FragNormal);\n"
    "  float diff = max(dot(norm, normalize(lightDir)), 0.0);\n"
    "  vec3 baseColor = objectColor;\n"
    "  if (useTexture == 1) {\n"
    "    baseColor = texture(texSampler, TexCoord).rgb * objectColor;\n"
    "  }\n"
    "  vec3 lighting = (0.40 + 0.60 * diff) * baseColor;\n"
    "  FragColor = vec4(lighting, 1.0);\n"
    "}\n";

struct Vertex {
  vec3 pos;
  vec3 normal;
  vec2 uv;
};

struct Mesh {
  GLuint VAO;
  GLuint VBO;
  int vertexCount;
};

struct Obstacle {
  int lane;
  float z;
  int type;
};

struct Coin {
  int lane;
  float z;
  bool collected;
};

struct SideItem {
  float x;
  float z;
  vec3 scale;
  vec3 color;
  float rotY;
  int kind;      // 0: building, 1: lamp post, 2: 10+ vertex shape
  int meshIndex; // 0: 5-prism (10v), 1: 6-prism (12v), 2: 10-pyramid (11v)
};

GLuint loadShaders(const char *vertexShaderCode, const char *fragmentShaderCode) {
  GLuint program = glCreateProgram();

  GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
  glShaderSource(vertexShader, 1, &vertexShaderCode, nullptr);
  glCompileShader(vertexShader);

  GLint success;
  char infoLog[512];
  glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);
  if (!success) {
    glGetShaderInfoLog(vertexShader, 512, NULL, infoLog);
    cout << "VERTEX SHADER ERROR:\n" << infoLog << endl;
    return 0;
  }

  GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
  glShaderSource(fragmentShader, 1, &fragmentShaderCode, nullptr);
  glCompileShader(fragmentShader);

  glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);
  if (!success) {
    glGetShaderInfoLog(fragmentShader, 512, NULL, infoLog);
    cout << "FRAGMENT SHADER ERROR:\n" << infoLog << endl;
    return 0;
  }

  glAttachShader(program, vertexShader);
  glAttachShader(program, fragmentShader);
  glLinkProgram(program);

  glGetProgramiv(program, GL_LINK_STATUS, &success);
  if (!success) {
    glGetProgramInfoLog(program, 512, NULL, infoLog);
    cout << "SHADER LINK ERROR:\n" << infoLog << endl;
    return 0;
  }

  glDeleteShader(vertexShader);
  glDeleteShader(fragmentShader);
  return program;
}

GLuint loadTexture(const string &filename) {
  std::filesystem::path filePath = filename;
  if (!std::filesystem::exists(filePath)) {
    std::filesystem::path srcPath = std::filesystem::path(__FILE__).parent_path() / filename;
    if (std::filesystem::exists(srcPath)) {
      filePath = srcPath;
    }
  }

  stbi_set_flip_vertically_on_load(true);
  int width = 0, height = 0, nrChannels = 0;
  unsigned char *data = stbi_load(filePath.string().c_str(), &width, &height, &nrChannels, 0);
  if (!data) {
    cout << "Failed to load texture: " << filePath.string() << endl;
    return 0;
  }

  GLenum format = GL_RGB;
  if (nrChannels == 4) format = GL_RGBA;
  else if (nrChannels == 1) format = GL_RED;

  GLuint texID = 0;
  glGenTextures(1, &texID);
  glBindTexture(GL_TEXTURE_2D, texID);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
  glGenerateMipmap(GL_TEXTURE_2D);

  stbi_image_free(data);
  return texID;
}

Mesh createMesh(const vector<Vertex> &verts) {
  Mesh m;
  glGenVertexArrays(1, &m.VAO);
  glGenBuffers(1, &m.VBO);

  glBindVertexArray(m.VAO);
  glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
  glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);

  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)0);
  glEnableVertexAttribArray(0);

  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(3 * sizeof(float)));
  glEnableVertexAttribArray(1);

  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void *)(6 * sizeof(float)));
  glEnableVertexAttribArray(2);

  m.vertexCount = (int)verts.size();
  return m;
}

void addQuad(vector<Vertex> &v, vec3 p0, vec3 p1, vec3 p2, vec3 p3, vec3 n) {
  v.push_back({p0, n, {0.0f, 0.0f}});
  v.push_back({p1, n, {1.0f, 0.0f}});
  v.push_back({p2, n, {1.0f, 1.0f}});

  v.push_back({p0, n, {0.0f, 0.0f}});
  v.push_back({p2, n, {1.0f, 1.0f}});
  v.push_back({p3, n, {0.0f, 1.0f}});
}

Mesh createCubeMesh() {
  vector<Vertex> v;
  addQuad(v, {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, { 0, 0, 1});
  addQuad(v, { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0, 0,-1});
  addQuad(v, {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f}, {-1, 0, 0});
  addQuad(v, { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f}, { 1, 0, 0});
  addQuad(v, {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0, 1, 0});
  addQuad(v, {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f}, { 0,-1, 0});
  return createMesh(v);
}

Mesh createPrismMesh(int sides) {
  vector<Vertex> v;
  float pi = 3.1415926f;
  float r = 0.5f;

  for (int i = 0; i < sides; i++) {
    float a0 = 2.0f * pi * i / sides;
    float a1 = 2.0f * pi * (i + 1) / sides;
    float mid = (a0 + a1) * 0.5f;

    vec3 b0(r * cos(a0), -0.5f, r * sin(a0));
    vec3 b1(r * cos(a1), -0.5f, r * sin(a1));
    vec3 t0(r * cos(a0),  0.5f, r * sin(a0));
    vec3 t1(r * cos(a1),  0.5f, r * sin(a1));

    v.push_back({{0, -0.5f, 0}, {0, -1, 0}, {0.5f, 0.5f}});
    v.push_back({b1, {0, -1, 0}, {1, 0}});
    v.push_back({b0, {0, -1, 0}, {0, 0}});

    v.push_back({{0, 0.5f, 0}, {0, 1, 0}, {0.5f, 0.5f}});
    v.push_back({t0, {0, 1, 0}, {0, 1}});
    v.push_back({t1, {0, 1, 0}, {1, 1}});

    vec3 sideNormal = normalize(vec3(cos(mid), 0.0f, sin(mid)));
    addQuad(v, b0, b1, t1, t0, sideNormal);
  }
  return createMesh(v);
}

Mesh createPyramidMesh(int sides) {
  vector<Vertex> v;
  float pi = 3.1415926f;
  float r = 0.5f;
  vec3 apex(0.0f, 0.5f, 0.0f);

  for (int i = 0; i < sides; i++) {
    float a0 = 2.0f * pi * i / sides;
    float a1 = 2.0f * pi * (i + 1) / sides;

    vec3 b0(r * cos(a0), -0.5f, r * sin(a0));
    vec3 b1(r * cos(a1), -0.5f, r * sin(a1));

    v.push_back({{0, -0.5f, 0}, {0, -1, 0}, {0.5f, 0.5f}});
    v.push_back({b1, {0, -1, 0}, {1, 0}});
    v.push_back({b0, {0, -1, 0}, {0, 0}});

    vec3 n = normalize(cross(apex - b0, b1 - b0));
    v.push_back({b0, n, {0, 0}});
    v.push_back({b1, n, {1, 0}});
    v.push_back({apex, n, {0.5f, 1.0f}});
  }
  return createMesh(v);
}

Mesh createScreenQuad() {
  vector<Vertex> v;
  addQuad(v, {-1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, 0.0f},
             { 1.0f,  1.0f, 0.0f}, {-1.0f,  1.0f, 0.0f}, {0, 0, 1});
  return createMesh(v);
}

void drawMesh(GLuint shader, const Mesh &mesh, const mat4 &model, const vec3 &color, GLuint texID = 0) {
  glUniform1i(glGetUniformLocation(shader, "isOverlay"), 0);
  glUniformMatrix4fv(glGetUniformLocation(shader, "model"), 1, GL_FALSE, value_ptr(model));
  glUniform3fv(glGetUniformLocation(shader, "objectColor"), 1, value_ptr(color));

  if (texID != 0) {
    glUniform1i(glGetUniformLocation(shader, "useTexture"), 1);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texID);
    glUniform1i(glGetUniformLocation(shader, "texSampler"), 0);
  } else {
    glUniform1i(glGetUniformLocation(shader, "useTexture"), 0);
  }

  glBindVertexArray(mesh.VAO);
  glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
}

void windowResizeCallback(GLFWwindow *window, int width, int height) {
  if (width > 0 && height > 0) {
    currentWidth = width;
    currentHeight = height;
    glViewport(0, 0, width, height);
  }
}

void mouseCallback(GLFWwindow *window, double xpos, double ypos) {
  if (gameOver) return;

  if (firstMouse) {
    lastMouseX = xpos;
    lastMouseY = ypos;
    firstMouse = false;
  }

  float dx = (float)(xpos - lastMouseX) * 0.08f;
  float dy = (float)(lastMouseY - ypos) * 0.08f;
  lastMouseX = xpos;
  lastMouseY = ypos;

  yawOffset = glm::clamp(yawOffset + dx, -maxYaw, maxYaw);
  pitchOffset = glm::clamp(pitchOffset + dy, -maxPitch, maxPitch);
}

int main(int argc, char *argv[]) {
  if (argc > 0) {
    std::filesystem::path exePath = std::filesystem::canonical(argv[0]).parent_path();
    std::filesystem::current_path(exePath);
  }
  srand((unsigned int)time(NULL));

  glfwInit();
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

  GLFWwindow *window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, LECTURE_TITLE, NULL, NULL);
  glfwMakeContextCurrent(window);
  gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);

  glfwSetFramebufferSizeCallback(window, windowResizeCallback);
  glfwSetCursorPosCallback(window, mouseCallback);
  glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

  glEnable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  GLuint shader = loadShaders(VERTEX_SHADER, FRAGMENT_SHADER);
  if (!shader) return -1;

  Mesh cubeMesh = createCubeMesh();
  Mesh coinMesh = createPrismMesh(8);
  Mesh screenQuad = createScreenQuad();
  Mesh sideMeshes[3] = {
    createPrismMesh(5),
    createPrismMesh(6),
    createPyramidMesh(10)
  };

  GLuint barrierTex = loadTexture("barrier.jpg");
  GLuint pillarTex  = loadTexture("pillar.jpg");

  float laneX[3] = {-2.5f, 0.0f, 2.5f};
  int playerLane = 1;
  float playerX = 0.0f;
  float playerZ = 0.0f;

  float jumpY = 0.0f;
  float velY = 0.0f;
  bool isJumping = false;
  bool isSliding = false;
  float slideTimer = 0.0f;
  float eyeY = 1.6f;

  float gameTime = 0.0f;
  int coinCount = 0;
  float deathAlpha = 0.0f;

  const int roadCount = 10;
  float roadLength = 20.0f;
  float roadZ[roadCount];
  for (int i = 0; i < roadCount; i++) {
    roadZ[i] = -i * roadLength;
  }

  vector<Obstacle> obstacles;
  vector<Coin> coins;
  vector<SideItem> sideItems;
  float nextSpawnZ = -30.0f;
  float nextDecoZ = -12.0f;
  int decoStep = 0;

  vec3 buildingColors[4] = {
    vec3(0.32f, 0.35f, 0.40f),
    vec3(0.26f, 0.34f, 0.44f),
    vec3(0.42f, 0.36f, 0.30f),
    vec3(0.38f, 0.40f, 0.43f)
  };

  bool leftWasDown = false, rightWasDown = false;
  bool jumpWasDown = false, slideWasDown = false, rWasDown = false;

  float lastFrame = (float)glfwGetTime();
  cout << "Game Started! A/D: Lanes | Space: Jump | S: Slide | Mouse: Look | ESC: Quit" << endl;

  while (!glfwWindowShouldClose(window)) {
    float now = (float)glfwGetTime();
    float dt = glm::min(now - lastFrame, 0.05f);
    lastFrame = now;

    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
      glfwSetWindowShouldClose(window, true);
    }

    bool rDown = (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS);
    if (gameOver && rDown && !rWasDown) {
      playerLane = 1;
      playerX = 0.0f;
      playerZ = 0.0f;
      jumpY = 0.0f;
      velY = 0.0f;
      isJumping = false;
      isSliding = false;
      slideTimer = 0.0f;
      eyeY = 1.6f;
      gameTime = 0.0f;
      maxReachedSpeed = START_SPEED;
      coinCount = 0;
      gameOver = false;
      deathAlpha = 0.0f;
      yawOffset = 0.0f;
      pitchOffset = 0.0f;
      firstMouse = true;
      obstacles.clear();
      coins.clear();
      sideItems.clear();
      nextSpawnZ = -30.0f;
      nextDecoZ = -12.0f;
      decoStep = 0;
      for (int i = 0; i < roadCount; i++) roadZ[i] = -i * roadLength;
      string title = string(LECTURE_TITLE) + " | Coins: 0";
      glfwSetWindowTitle(window, title.c_str());
      cout << "Respawned!" << endl;
    }
    rWasDown = rDown;

    if (gameOver) {
      deathAlpha = glm::min(deathAlpha + dt * 1.5f, 0.48f);
    } else {
      bool leftDown = (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS ||
                       glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS);
      bool rightDown = (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS ||
                        glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS);

      if (leftDown && !leftWasDown && playerLane > 0) playerLane--;
      if (rightDown && !rightWasDown && playerLane < 2) playerLane++;
      leftWasDown = leftDown;
      rightWasDown = rightDown;

      playerX += (laneX[playerLane] - playerX) * glm::min(1.0f, 12.0f * dt);

      bool jumpDown = (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS ||
                       glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS ||
                       glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS);
      if (jumpDown && !jumpWasDown && !isJumping) {
        isJumping = true;
        isSliding = false;
        velY = 10.0f;
      }
      jumpWasDown = jumpDown;

      bool slideDown = (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS ||
                        glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS ||
                        glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS);
      if (slideDown && !slideWasDown) {
        if (isJumping) {
          velY = -14.0f;
        } else {
          isSliding = true;
          slideTimer = 0.85f;
        }
      }
      slideWasDown = slideDown;

      if (isJumping) {
        jumpY += velY * dt;
        velY -= 25.0f * dt;
        if (jumpY <= 0.0f) {
          jumpY = 0.0f;
          velY = 0.0f;
          isJumping = false;
        }
      }
      if (isSliding) {
        slideTimer -= dt;
        if (slideTimer <= 0.0f) isSliding = false;
      }

      float targetEyeY = jumpY + (isSliding ? 0.65f : 1.6f);
      eyeY += (targetEyeY - eyeY) * glm::min(1.0f, 14.0f * dt);

      gameTime += dt;
      float prevZ = playerZ;
      playerZ -= getPlayerVelocity(gameTime) * dt;

      for (int i = 0; i < roadCount; i++) {
        if (roadZ[i] - roadLength * 0.5f > playerZ + 15.0f) {
          roadZ[i] -= roadCount * roadLength;
        }
      }

      while (nextSpawnZ > playerZ - 140.0f) {
        int safeLane = rand() % 3;
        int fullCount = 0;

        for (int lane = 0; lane < 3; lane++) {
          if (lane == safeLane) {
            for (int c = 0; c < 3; c++) {
              coins.push_back({lane, nextSpawnZ - c * 2.5f, false});
            }
          } else if (rand() % 100 < 75) {
            int t = rand() % 3;
            if (t == 2 && fullCount >= 2) t = 0;
            if (t == 2) fullCount++;
            obstacles.push_back({lane, nextSpawnZ, t});
          }
        }
        nextSpawnZ -= 24.0f;
      }

      while (nextDecoZ > playerZ - 150.0f) {
        for (int side = -1; side <= 1; side += 2) {
          SideItem item;
          item.z = nextDecoZ;
          item.rotY = (float)(rand() % 360);
          item.meshIndex = rand() % 3;

          if (decoStep % 2 == 0) {
            item.kind = 1;
            item.x = side * 4.8f;
            item.scale = vec3(0.22f, 4.2f, 0.22f);
            item.color = vec3(0.55f, 0.58f, 0.62f);
          } else if (rand() % 100 < 65) {
            item.kind = 0;
            item.x = side * (9.5f + (rand() % 30) / 10.0f);
            float w = 3.2f + (rand() % 20) / 10.0f;
            float d = 3.2f + (rand() % 20) / 10.0f;
            float h = 4.0f + (rand() % 65) / 10.0f;
            item.scale = vec3(w, h, d);
            item.color = buildingColors[rand() % 4];
          } else {
            item.kind = 2;
            item.x = side * (7.2f + (rand() % 25) / 10.0f);
            float w = 1.6f + (rand() % 10) / 10.0f;
            float h = 2.8f + (rand() % 30) / 10.0f;
            item.scale = vec3(w, h, w);
            item.color = vec3(0.22f, 0.52f, 0.28f);
          }
          sideItems.push_back(item);
        }
        nextDecoZ -= 12.0f;
        decoStep++;
      }

      float playerTop = jumpY + (isSliding ? 0.8f : 1.8f);
      float playerBottom = jumpY;

      for (int i = 0; i < (int)coins.size(); i++) {
        if (coins[i].collected) continue;
        bool hitX = fabs(playerX - laneX[coins[i].lane]) < 0.9f;
        bool hitZ = (playerZ - 0.5f <= coins[i].z + 0.5f) && (prevZ + 0.5f >= coins[i].z - 0.5f);
        bool hitY = (playerTop >= 0.5f) && (playerBottom <= 1.5f);
        if (hitX && hitZ && hitY) {
          coins[i].collected = true;
          coinCount++;
          string title = string(LECTURE_TITLE) + " | Coins: " + to_string(coinCount);
          glfwSetWindowTitle(window, title.c_str());
        }
      }

      for (int i = 0; i < (int)obstacles.size(); i++) {
        float ox = laneX[obstacles[i].lane];
        float halfD = (obstacles[i].type == 2) ? 1.8f : 0.45f;
        float obsMinY = 0.0f, obsMaxY = 0.9f;

        if (obstacles[i].type == 1) {
          obsMinY = 1.15f;
          obsMaxY = 2.6f;
        } else if (obstacles[i].type == 2) {
          obsMinY = 0.0f;
          obsMaxY = 3.2f;
        }

        bool hitX = fabs(playerX - ox) < 1.3f;
        bool hitZ = (playerZ - 0.4f <= obstacles[i].z + halfD) && (prevZ + 0.4f >= obstacles[i].z - halfD);
        bool hitY = (playerTop > obsMinY) && (playerBottom < obsMaxY);

        if (hitX && hitZ && hitY) {
          gameOver = true;
          deathAlpha = 0.0f;
          string deadTitle = string(LECTURE_TITLE) + " | YOU DIED! Coins: " + to_string(coinCount) +
                             " | R: Respawn | ESC: Quit";
          glfwSetWindowTitle(window, deadTitle.c_str());
          cout << "-----------------------------" << endl;
          cout << "YOU DIED! Total Coins: " << coinCount << endl;
          cout << "Press R to Respawn or ESC to Quit" << endl;
          cout << "-----------------------------" << endl;
          break;
        }
      }

      for (int i = (int)obstacles.size() - 1; i >= 0; i--) {
        if (obstacles[i].z > playerZ + 12.0f) obstacles.erase(obstacles.begin() + i);
      }
      for (int i = (int)coins.size() - 1; i >= 0; i--) {
        if (coins[i].collected || coins[i].z > playerZ + 12.0f) coins.erase(coins.begin() + i);
      }
      for (int i = (int)sideItems.size() - 1; i >= 0; i--) {
        if (sideItems[i].z > playerZ + 15.0f) sideItems.erase(sideItems.begin() + i);
      }
    }

    glEnable(GL_DEPTH_TEST);
    glClearColor(0.12f, 0.16f, 0.28f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glUseProgram(shader);

    vec3 camPos(playerX, eyeY, playerZ);
    float radYaw = radians(-90.0f + yawOffset);
    float radPitch = radians(-8.0f + pitchOffset);
    vec3 camFront = normalize(vec3(
      cos(radYaw) * cos(radPitch),
      sin(radPitch),
      sin(radYaw) * cos(radPitch)
    ));

    mat4 view = lookAt(camPos, camPos + camFront, vec3(0.0f, 1.0f, 0.0f));
    mat4 proj = perspective(radians(60.0f), (float)currentWidth / (float)currentHeight, 0.1f, 180.0f);

    glUniformMatrix4fv(glGetUniformLocation(shader, "view"), 1, GL_FALSE, value_ptr(view));
    glUniformMatrix4fv(glGetUniformLocation(shader, "projection"), 1, GL_FALSE, value_ptr(proj));
    glUniform3f(glGetUniformLocation(shader, "lightDir"), 0.4f, 1.0f, 0.6f);

    for (int i = 0; i < roadCount; i++) {
      mat4 m = translate(mat4(1.0f), vec3(0.0f, -0.1f, roadZ[i]));
      m = scale(m, vec3(8.5f, 0.2f, roadLength + 0.05f));
      drawMesh(shader, cubeMesh, m, vec3(0.22f, 0.22f, 0.25f));

      mat4 g = translate(mat4(1.0f), vec3(0.0f, -0.15f, roadZ[i]));
      g = scale(g, vec3(45.0f, 0.15f, roadLength + 0.05f));
      drawMesh(shader, cubeMesh, g, vec3(0.15f, 0.38f, 0.18f));

      for (float lx = -1.25f; lx <= 1.25f; lx += 2.5f) {
        mat4 l = translate(mat4(1.0f), vec3(lx, 0.01f, roadZ[i]));
        l = scale(l, vec3(0.12f, 0.02f, roadLength));
        drawMesh(shader, cubeMesh, l, vec3(0.9f, 0.9f, 0.9f));
      }
    }

    for (int i = 0; i < (int)obstacles.size(); i++) {
      float ox = laneX[obstacles[i].lane];
      float oz = obstacles[i].z;

      if (obstacles[i].type == 0) {
        mat4 board = translate(mat4(1.0f), vec3(ox, 0.60f, oz));
        board = scale(board, vec3(2.0f, 0.55f, 0.35f));
        drawMesh(shader, cubeMesh, board, vec3(1.0f, 1.0f, 1.0f), barrierTex);

        for (float s = -0.92f; s <= 0.92f; s += 1.84f) {
          mat4 post = translate(mat4(1.0f), vec3(ox + s, 0.45f, oz));
          post = scale(post, vec3(0.18f, 0.90f, 0.40f));
          drawMesh(shader, cubeMesh, post, vec3(1.0f, 1.0f, 1.0f), pillarTex);
        }
      } else if (obstacles[i].type == 1) {
        mat4 bar = translate(mat4(1.0f), vec3(ox, 1.90f, oz));
        bar = scale(bar, vec3(2.15f, 1.45f, 0.55f));
        drawMesh(shader, cubeMesh, bar, vec3(1.0f, 1.0f, 1.0f), barrierTex);

        for (float s = -0.98f; s <= 0.98f; s += 1.96f) {
          mat4 leg = translate(mat4(1.0f), vec3(ox + s, 1.32f, oz));
          leg = scale(leg, vec3(0.20f, 2.65f, 0.60f));
          drawMesh(shader, cubeMesh, leg, vec3(1.0f, 1.0f, 1.0f), pillarTex);
        }
      } else {
        mat4 wall = translate(mat4(1.0f), vec3(ox, 1.6f, oz));
        wall = scale(wall, vec3(2.0f, 3.2f, 3.4f));
        drawMesh(shader, cubeMesh, wall, vec3(1.0f, 1.0f, 1.0f), barrierTex);

        for (float sx = -0.98f; sx <= 0.98f; sx += 1.96f) {
          for (float sz = -1.65f; sz <= 1.65f; sz += 3.3f) {
            mat4 col = translate(mat4(1.0f), vec3(ox + sx, 1.6f, oz + sz));
            col = scale(col, vec3(0.24f, 3.25f, 0.24f));
            drawMesh(shader, cubeMesh, col, vec3(1.0f, 1.0f, 1.0f), pillarTex);
          }
        }
      }
    }

    for (int i = 0; i < (int)coins.size(); i++) {
      if (coins[i].collected) continue;
      mat4 m = translate(mat4(1.0f), vec3(laneX[coins[i].lane], 1.0f, coins[i].z));
      m = rotate(m, now * 3.0f, vec3(0.0f, 1.0f, 0.0f));
      m = rotate(m, radians(90.0f), vec3(1.0f, 0.0f, 0.0f));
      m = scale(m, vec3(0.65f, 0.12f, 0.65f));
      drawMesh(shader, coinMesh, m, vec3(1.0f, 0.84f, 0.0f));
    }

    for (int i = 0; i < (int)sideItems.size(); i++) {
      SideItem &it = sideItems[i];
      if (it.kind == 0) {
        mat4 m = translate(mat4(1.0f), vec3(it.x, it.scale.y * 0.5f, it.z));
        m = scale(m, it.scale);
        drawMesh(shader, cubeMesh, m, it.color);
      } else if (it.kind == 1) {
        mat4 pole = translate(mat4(1.0f), vec3(it.x, it.scale.y * 0.5f, it.z));
        pole = scale(pole, it.scale);
        drawMesh(shader, cubeMesh, pole, it.color);

        float armDir = (it.x < 0.0f) ? 0.55f : -0.55f;
        mat4 arm = translate(mat4(1.0f), vec3(it.x + armDir, it.scale.y, it.z));
        arm = scale(arm, vec3(1.25f, 0.16f, 0.16f));
        drawMesh(shader, cubeMesh, arm, it.color);

        mat4 bulb = translate(mat4(1.0f), vec3(it.x + armDir * 1.8f, it.scale.y - 0.12f, it.z));
        bulb = scale(bulb, vec3(0.32f, 0.18f, 0.32f));
        drawMesh(shader, cubeMesh, bulb, vec3(1.0f, 0.90f, 0.45f));
      } else {
        mat4 m = translate(mat4(1.0f), vec3(it.x, it.scale.y * 0.5f, it.z));
        m = rotate(m, radians(it.rotY), vec3(0.0f, 1.0f, 0.0f));
        m = scale(m, it.scale);
        drawMesh(shader, sideMeshes[it.meshIndex], m, it.color);
      }
    }

    if (gameOver) {
      glDisable(GL_DEPTH_TEST);
      glUniform1i(glGetUniformLocation(shader, "isOverlay"), 1);
      glUniform3f(glGetUniformLocation(shader, "objectColor"), 0.80f, 0.05f, 0.05f);
      glUniform1f(glGetUniformLocation(shader, "alpha"), deathAlpha);
      glBindVertexArray(screenQuad.VAO);
      glDrawArrays(GL_TRIANGLES, 0, screenQuad.vertexCount);
    }

    glfwSwapBuffers(window);
    glfwPollEvents();
  }

  glDeleteTextures(1, &barrierTex);
  glDeleteTextures(1, &pillarTex);
  glDeleteProgram(shader);
  glfwTerminate();
  return 0;
}