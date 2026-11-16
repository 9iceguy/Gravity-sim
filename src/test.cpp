// Beginner-friendly 3D N-body gravity simulator.

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <glad/glad.h>
#include <GLFW/glfw3.h>

struct Vec3
{
    double x, y, z;
    Vec3 operator+(const Vec3 &v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec3 operator-(const Vec3 &v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec3 operator*(double n) const { return {x * n, y * n, z * n}; }
    Vec3 &operator+=(const Vec3 &v)
    {
        x += v.x;
        y += v.y;
        z += v.z;
        return *this;
    }
};

Vec3 normalize(const Vec3 &v)
{
    const double size = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return size > 0.0 ? v * (1.0 / size) : Vec3{0, 0, 0};
}

double length(const Vec3 &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

struct Body
{
    int id;
    Vec3 position;
    Vec3 velocity;
    double mass;
    double radius;
    bool blackHole;
    double captureRadius;
};

constexpr double GRAVITY = 0.0002959122083;         // AU^3 / (solar mass * day^2)
constexpr double SPEED_OF_LIGHT = 173.144632674240; // AU / day

Vec3 relativisticAcceleration(const Body &source, const Body &target)
{
    Vec3 separation = target.position - source.position;
    double distanceSquared = separation.x * separation.x + separation.y * separation.y + separation.z * separation.z + 0.00000001;
    double distance = std::sqrt(distanceSquared);
    double inverseDistance = 1.0 / distance;
    double mu = GRAVITY * source.mass;
    Vec3 relativeVelocity = target.velocity - source.velocity;
    double radialVelocity = separation.x * relativeVelocity.x + separation.y * relativeVelocity.y + separation.z * relativeVelocity.z;
    double lightSquared = SPEED_OF_LIGHT * SPEED_OF_LIGHT;
    double velocitySquared = relativeVelocity.x * relativeVelocity.x + relativeVelocity.y * relativeVelocity.y + relativeVelocity.z * relativeVelocity.z;

    // Leading 1PN correction for a weak Schwarzschild field.
    double correctionFactor = 1.0 - 4.0 * mu * inverseDistance / lightSquared + velocitySquared / lightSquared - 4.0 * radialVelocity * radialVelocity * inverseDistance * inverseDistance / lightSquared;
    Vec3 acceleration = separation * (mu * inverseDistance * inverseDistance * inverseDistance * correctionFactor);
    acceleration += relativeVelocity * (-4.0 * mu * radialVelocity * inverseDistance * inverseDistance * inverseDistance / lightSquared);
    return acceleration;
}

bool loadHorizonsData(std::vector<Body> &bodies)
{
    std::ifstream file("solar_system.csv");
    if (!file)
        return false;

    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        std::stringstream stream(line);
        std::string field;
        std::vector<double> values;
        while (std::getline(stream, field, ','))
        {
            try
            {
                values.push_back(std::stod(field));
            }
            catch (...)
            {
                values.clear();
                break;
            }
        }
        if (values.size() != 9)
            continue;
        bodies.push_back({0, {values[0], values[1], values[2]}, {values[3], values[4], values[5]}, values[6], values[7], values[8] != 0.0, 0.0});
    }
    return bodies.size() >= 2;
}

struct Mat4
{
    float v[16]{};
};

Mat4 identity()
{
    Mat4 m{};
    m.v[0] = m.v[5] = m.v[10] = m.v[15] = 1.0f;
    return m;
}

Mat4 multiply(const Mat4 &a, const Mat4 &b)
{
    Mat4 result{};
    for (int column = 0; column < 4; ++column)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                result.v[column * 4 + row] += a.v[k * 4 + row] * b.v[column * 4 + k];
    return result;
}

Mat4 perspective(float fov, float aspect, float nearPlane, float farPlane)
{
    const float f = 1.0f / std::tan(fov * 0.5f);
    Mat4 m{};
    m.v[0] = f / aspect;
    m.v[5] = f;
    m.v[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    m.v[11] = -1.0f;
    m.v[14] = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);
    return m;
}

Mat4 cameraMatrix(float distance, float yaw, float pitch)
{
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    Vec3 eye{distance * cp * sy, distance * sp, distance * cp * cy};
    Vec3 forward{-eye.x / distance, -eye.y / distance, -eye.z / distance};
    Vec3 right{cy, 0.0, -sy};
    Vec3 up{-sp * sy, cp, -sp * cy};

    Mat4 m = identity();
    m.v[0] = static_cast<float>(right.x);
    m.v[1] = static_cast<float>(right.y);
    m.v[2] = static_cast<float>(right.z);
    m.v[4] = static_cast<float>(up.x);
    m.v[5] = static_cast<float>(up.y);
    m.v[6] = static_cast<float>(up.z);
    m.v[8] = static_cast<float>(-forward.x);
    m.v[9] = static_cast<float>(-forward.y);
    m.v[10] = static_cast<float>(-forward.z);
    m.v[12] = static_cast<float>(-(right.x * eye.x + right.y * eye.y + right.z * eye.z));
    m.v[13] = static_cast<float>(-(up.x * eye.x + up.y * eye.y + up.z * eye.z));
    m.v[14] = static_cast<float>(forward.x * eye.x + forward.y * eye.y + forward.z * eye.z);
    return m;
}

GLuint compileShader(GLenum type, const char *source);

struct HudRenderer
{
    GLuint solidProgram = 0;
    GLuint solidVao = 0;
    GLuint solidVbo = 0;
    GLuint textProgram = 0;
    GLuint textVao = 0;
    GLuint textVbo = 0;
    GLuint texture = 0;
};

std::array<uint8_t, 7> glyphBitmap(unsigned char ch)
{
    std::array<uint8_t, 7> rows{};
    switch (ch)
    {
        case ' ': rows = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}; break;
        case 'A': rows = {0x7E, 0x11, 0x11, 0x7E, 0x00, 0x00, 0x00}; break;
        case 'B': rows = {0x7F, 0x49, 0x49, 0x36, 0x00, 0x00, 0x00}; break;
        case 'C': rows = {0x3E, 0x41, 0x41, 0x22, 0x00, 0x00, 0x00}; break;
        case 'D': rows = {0x7F, 0x41, 0x22, 0x1C, 0x00, 0x00, 0x00}; break;
        case 'E': rows = {0x7F, 0x49, 0x49, 0x41, 0x00, 0x00, 0x00}; break;
        case 'F': rows = {0x7F, 0x09, 0x09, 0x01, 0x00, 0x00, 0x00}; break;
        case 'G': rows = {0x3E, 0x41, 0x49, 0x7A, 0x00, 0x00, 0x00}; break;
        case 'H': rows = {0x7F, 0x08, 0x08, 0x7F, 0x00, 0x00, 0x00}; break;
        case 'I': rows = {0x00, 0x41, 0x7F, 0x41, 0x00, 0x00, 0x00}; break;
        case 'J': rows = {0x20, 0x40, 0x41, 0x3F, 0x00, 0x00, 0x00}; break;
        case 'K': rows = {0x7F, 0x08, 0x14, 0x22, 0x00, 0x00, 0x00}; break;
        case 'L': rows = {0x7F, 0x40, 0x40, 0x40, 0x00, 0x00, 0x00}; break;
        case 'M': rows = {0x7F, 0x02, 0x04, 0x02, 0x7F, 0x00, 0x00}; break;
        case 'N': rows = {0x7F, 0x04, 0x08, 0x7F, 0x00, 0x00, 0x00}; break;
        case 'O': rows = {0x3E, 0x41, 0x41, 0x3E, 0x00, 0x00, 0x00}; break;
        case 'P': rows = {0x7F, 0x09, 0x09, 0x06, 0x00, 0x00, 0x00}; break;
        case 'Q': rows = {0x3E, 0x41, 0x21, 0x5E, 0x00, 0x00, 0x00}; break;
        case 'R': rows = {0x7F, 0x09, 0x19, 0x66, 0x00, 0x00, 0x00}; break;
        case 'S': rows = {0x46, 0x49, 0x49, 0x31, 0x00, 0x00, 0x00}; break;
        case 'T': rows = {0x01, 0x01, 0x7F, 0x01, 0x01, 0x00, 0x00}; break;
        case 'U': rows = {0x3F, 0x40, 0x40, 0x3F, 0x00, 0x00, 0x00}; break;
        case 'V': rows = {0x1F, 0x20, 0x40, 0x20, 0x1F, 0x00, 0x00}; break;
        case 'W': rows = {0x7F, 0x20, 0x18, 0x20, 0x7F, 0x00, 0x00}; break;
        case 'X': rows = {0x63, 0x14, 0x08, 0x14, 0x63, 0x00, 0x00}; break;
        case 'Y': rows = {0x07, 0x08, 0x70, 0x08, 0x07, 0x00, 0x00}; break;
        case 'Z': rows = {0x61, 0x51, 0x49, 0x45, 0x43, 0x00, 0x00}; break;
        case '0': rows = {0x3E, 0x51, 0x49, 0x3E, 0x00, 0x00, 0x00}; break;
        case '1': rows = {0x00, 0x42, 0x7F, 0x40, 0x00, 0x00, 0x00}; break;
        case '2': rows = {0x62, 0x51, 0x49, 0x46, 0x00, 0x00, 0x00}; break;
        case '3': rows = {0x21, 0x49, 0x49, 0x36, 0x00, 0x00, 0x00}; break;
        case '4': rows = {0x18, 0x14, 0x12, 0x7F, 0x00, 0x00, 0x00}; break;
        case '5': rows = {0x47, 0x49, 0x49, 0x31, 0x00, 0x00, 0x00}; break;
        case '6': rows = {0x3E, 0x49, 0x49, 0x32, 0x00, 0x00, 0x00}; break;
        case '7': rows = {0x01, 0x79, 0x09, 0x01, 0x00, 0x00, 0x00}; break;
        case '8': rows = {0x36, 0x49, 0x49, 0x36, 0x00, 0x00, 0x00}; break;
        case '9': rows = {0x06, 0x49, 0x49, 0x3E, 0x00, 0x00, 0x00}; break;
        case '+': rows = {0x08, 0x08, 0x3E, 0x08, 0x08, 0x00, 0x00}; break;
        case '-': rows = {0x08, 0x08, 0x08, 0x08, 0x08, 0x00, 0x00}; break;
        case '/': rows = {0x40, 0x20, 0x10, 0x08, 0x04, 0x00, 0x00}; break;
        case ':': rows = {0x00, 0x36, 0x36, 0x00, 0x00, 0x00, 0x00}; break;
        case '.': rows = {0x00, 0x60, 0x60, 0x00, 0x00, 0x00, 0x00}; break;
        case '[': rows = {0x7F, 0x41, 0x41, 0x00, 0x00, 0x00, 0x00}; break;
        case ']': rows = {0x00, 0x41, 0x41, 0x7F, 0x00, 0x00, 0x00}; break;
        case '(' : rows = {0x00, 0x3E, 0x41, 0x00, 0x00, 0x00, 0x00}; break;
        case ')' : rows = {0x00, 0x41, 0x3E, 0x00, 0x00, 0x00, 0x00}; break;
        case '=': rows = {0x14, 0x14, 0x14, 0x14, 0x14, 0x00, 0x00}; break;
        case '_': rows = {0x40, 0x40, 0x40, 0x40, 0x40, 0x00, 0x00}; break;
        case ',': rows = {0x00, 0x00, 0x60, 0x60, 0x00, 0x00, 0x00}; break;
        case '\'': rows = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}; break;
        default: rows = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}; break;
    }
    return rows;
}

void configureHudRenderer(HudRenderer &hud)
{
    const char *solidVertex = R"glsl(#version 330 core
        layout(location = 0) in vec2 aPosition;
        uniform vec4 uColor;
        out vec4 vColor;
        void main()
        {
            gl_Position = vec4(aPosition, 0.0, 1.0);
            vColor = uColor;
        }
    )glsl";
    const char *solidFragment = R"glsl(#version 330 core
        in vec4 vColor;
        out vec4 fragmentColor;
        void main()
        {
            fragmentColor = vColor;
        }
    )glsl";

    const char *textVertex = R"glsl(#version 330 core
        layout(location = 0) in vec2 aPosition;
        layout(location = 1) in vec2 aTexCoord;
        out vec2 vTexCoord;
        void main()
        {
            gl_Position = vec4(aPosition, 0.0, 1.0);
            vTexCoord = aTexCoord;
        }
    )glsl";
    const char *textFragment = R"glsl(#version 330 core
        in vec2 vTexCoord;
        uniform sampler2D uTexture;
        uniform vec4 uColor;
        out vec4 fragmentColor;
        void main()
        {
            float alpha = texture(uTexture, vTexCoord).r;
            fragmentColor = vec4(uColor.rgb, alpha * uColor.a);
        }
    )glsl";

    hud.solidProgram = glCreateProgram();
    GLuint solidVertexShader = compileShader(GL_VERTEX_SHADER, solidVertex);
    GLuint solidFragmentShader = compileShader(GL_FRAGMENT_SHADER, solidFragment);
    glAttachShader(hud.solidProgram, solidVertexShader);
    glAttachShader(hud.solidProgram, solidFragmentShader);
    glLinkProgram(hud.solidProgram);
    glDeleteShader(solidVertexShader);
    glDeleteShader(solidFragmentShader);

    hud.textProgram = glCreateProgram();
    GLuint textVertexShader = compileShader(GL_VERTEX_SHADER, textVertex);
    GLuint textFragmentShader = compileShader(GL_FRAGMENT_SHADER, textFragment);
    glAttachShader(hud.textProgram, textVertexShader);
    glAttachShader(hud.textProgram, textFragmentShader);
    glLinkProgram(hud.textProgram);
    glDeleteShader(textVertexShader);
    glDeleteShader(textFragmentShader);

    glGenVertexArrays(1, &hud.solidVao);
    glGenBuffers(1, &hud.solidVbo);
    glGenVertexArrays(1, &hud.textVao);
    glGenBuffers(1, &hud.textVbo);

    std::vector<unsigned char> atlas(128 * 128 * 4, 0);
    int cell = 8;
    for (unsigned char ch = 32; ch < 127; ++ch)
    {
        const std::array<uint8_t, 7> rows = glyphBitmap(ch);
        const int atlasX = (ch % 16) * cell;
        const int atlasY = (ch / 16) * cell;
        for (int row = 0; row < 7; ++row)
        {
            for (int col = 0; col < 5; ++col)
            {
                if ((rows[row] >> (4 - col)) & 1u)
                {
                    const int px = atlasX + col + 1;
                    const int py = atlasY + row + 1;
                    const int idx = (py * 128 + px) * 4;
                    atlas[idx] = 255;
                    atlas[idx + 1] = 255;
                    atlas[idx + 2] = 255;
                    atlas[idx + 3] = 255;
                }
            }
        }
    }

    glGenTextures(1, &hud.texture);
    glBindTexture(GL_TEXTURE_2D, hud.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void drawSolidQuad(const HudRenderer &hud, float x0, float y0, float width, float height, float r, float g, float b, float a)
{
    const std::array<float, 12> vertices = {
        x0, y0,
        x0, y0 + height,
        x0 + width, y0,
        x0 + width, y0,
        x0, y0 + height,
        x0 + width, y0 + height
    };

    glBindVertexArray(hud.solidVao);
    glBindBuffer(GL_ARRAY_BUFFER, hud.solidVbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glUseProgram(hud.solidProgram);
    glUniform4f(glGetUniformLocation(hud.solidProgram, "uColor"), r, g, b, a);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void drawHudText(const HudRenderer &hud, float xNdc, float yNdc, const std::string &text, float scale, float r, float g, float b, float a)
{
    if (text.empty())
        return;

    std::vector<float> vertices;
    float cursor = xNdc;
    const float cellWidth = scale * 0.055f;
    const float cellHeight = scale * 0.074f;
    for (char ch : text)
    {
        const unsigned char value = static_cast<unsigned char>(ch);
        const auto rows = glyphBitmap(value);
        const float glyphWidth = cellWidth * 6.0f;
        for (int row = 0; row < 7; ++row)
        {
            for (int col = 0; col < 5; ++col)
            {
                if ((rows[row] >> (4 - col)) & 1u)
                {
                    const float x0 = cursor + col * cellWidth;
                    const float y0 = yNdc + row * cellHeight;
                    const float u0 = (value % 16) * 8.0f / 128.0f;
                    const float v0 = (value / 16) * 8.0f / 128.0f;
                    const float u1 = u0 + 6.0f / 128.0f;
                    const float v1 = v0 + 8.0f / 128.0f;
                    vertices.insert(vertices.end(), {
                        x0, y0, u0, v0,
                        x0, y0 + cellHeight, u0, v1,
                        x0 + cellWidth, y0, u1, v0,
                        x0 + cellWidth, y0, u1, v0,
                        x0, y0 + cellHeight, u0, v1,
                        x0 + cellWidth, y0 + cellHeight, u1, v1
                    });
                }
            }
        }
        cursor += cellWidth * 6.0f + cellWidth * 0.5f;
    }

    if (vertices.empty())
        return;

    glBindTexture(GL_TEXTURE_2D, hud.texture);
    glBindVertexArray(hud.textVao);
    glBindBuffer(GL_ARRAY_BUFFER, hud.textVbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void *>(2 * sizeof(float)));
    glUseProgram(hud.textProgram);
    glUniform4f(glGetUniformLocation(hud.textProgram, "uColor"), r, g, b, a);
    glUniform1i(glGetUniformLocation(hud.textProgram, "uTexture"), 0);
    glActiveTexture(GL_TEXTURE0);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 4));
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void drawHudPanel(const HudRenderer &hud, float xNdc, float yNdc, float width, float height)
{
    drawSolidQuad(hud, xNdc, yNdc, width, height, 0.07f, 0.08f, 0.14f, 0.78f);
    drawSolidQuad(hud, xNdc, yNdc + height - 0.012f, width, 0.012f, 0.28f, 0.62f, 0.95f, 0.9f);
}

GLuint compileShader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success)
    {
        char message[1024];
        glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
        std::cerr << "Shader error: " << message << '\n';
    }
    return shader;
}

int screenWidth = 1000;
int screenHeight = 700;

void framebufferSizeCallback(GLFWwindow *, int width, int height)
{
    screenWidth = width;
    screenHeight = height;
    glViewport(0, 0, width, height);
}

int main()
{
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow *window = glfwCreateWindow(screenWidth, screenHeight, "3D Gravity Simulator", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create window\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    HudRenderer hud;
    configureHudRenderer(hud);

    const char *vertexSource = R"glsl(#version 330 core
        layout(location = 0) in vec3 aPosition;
        layout(location = 1) in vec3 aColor;
        layout(location = 2) in float aSize;
        uniform mat4 uMvp;
        out vec3 color;
        void main() { gl_Position = uMvp * vec4(aPosition, 1.0); color = aColor; gl_PointSize = aSize; }
    )glsl";
    const char *fragmentSource = R"glsl(#version 330 core
        in vec3 color;
        out vec4 fragmentColor;
        void main() {
            vec2 point = gl_PointCoord - vec2(0.5);
            if (dot(point, point) > 0.25) discard;
            fragmentColor = vec4(color, 1.0);
        }
    )glsl";

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    GLuint program = glCreateProgram();
    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void *)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void *)(6 * sizeof(float)));
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_DEPTH_TEST);

    std::vector<Body> bodies;
    int nextBodyId = 1;
    auto addBody = [&](Vec3 p, Vec3 v, double mass, double radius, bool blackHole = false)
    {
        bodies.push_back({nextBodyId++, p, v, mass, radius, blackHole, blackHole ? 0.08 : 0.0});
    };
    auto resetSolarSystem = [&]()
    {
        bodies.clear();
        const double sunMass = 1.0;
        if (loadHorizonsData(bodies))
        {
            for (Body &body : bodies)
                body.id = nextBodyId++;
            addBody({8.0, 3.0, -4.0}, {0.0, -0.003, 0.001}, 0.05, 22, true);
            std::cout << "Loaded NASA/JPL Horizons data from solar_system.csv\n";
            return;
        }
        std::cerr << "solar_system.csv not found; using fallback orbit data.\n";
        addBody({0, 0, 0}, {0, 0, 0}, sunMass, 18, false);
        struct Planet
        {
            double distance, mass, z;
        } planets[] = {{0.39, 1.65e-7, 0}, {0.72, 2.45e-6, 0.01}, {1.0, 3.0e-6, -0.01}, {1.52, 3.2e-7, 0.02}, {5.2, 0.00095, -0.03}};
        for (const Planet &planet : planets)
        {
            const double speed = std::sqrt(GRAVITY * sunMass / planet.distance);
            addBody({planet.distance, 0, planet.z}, {0, speed, 0}, planet.mass, 7, false);
        }
        addBody({8.0, 3.0, -4.0}, {0, -0.003, 0.001}, 0.05, 22, true);
    };
    resetSolarSystem();

    bool paused = false;
    bool previousSpace = false;
    bool previousR = false;
    bool previousLeftClick = false;
    bool previousRightClick = false;
    double simulationStep = 0.02;
    double simulationTime = 0.0;
    std::ofstream positionLog("body_positions.csv");
    if (positionLog)
        positionLog << "time_days,body_id,x_au,y_au,z_au,mass_solar_masses,black_hole\n";
    float cameraDistance = 10.0f;
    float cameraYaw = 0.7f;
    float cameraPitch = 0.35f;

    while (!glfwWindowShouldClose(window))
    {
        const bool space = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
        const bool reset = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
        if (space && !previousSpace)
            paused = !paused;
        if (reset && !previousR)
            resetSolarSystem();
        previousSpace = space;
        previousR = reset;
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)
            cameraYaw -= 0.025f;
        if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS)
            cameraYaw += 0.025f;
        if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)
            cameraPitch = std::min(1.45f, cameraPitch + 0.02f);
        if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)
            cameraPitch = std::max(-1.45f, cameraPitch - 0.02f);
        if (glfwGetKey(window, GLFW_KEY_EQUAL) == GLFW_PRESS)
            cameraDistance = std::max(1.0f, cameraDistance - 0.1f);
        if (glfwGetKey(window, GLFW_KEY_MINUS) == GLFW_PRESS)
            cameraDistance = std::min(30.0f, cameraDistance + 0.1f);

        const bool leftClick = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        const bool rightClick = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        if ((leftClick && !previousLeftClick) || (rightClick && !previousRightClick))
        {
            double mouseX, mouseY;
            glfwGetCursorPos(window, &mouseX, &mouseY);
            const double aspect = static_cast<double>(screenWidth) / std::max(1, screenHeight);
            const double halfHeight = std::tan(0.5);
            const double ndcX = 2.0 * mouseX / std::max(1, screenWidth) - 1.0;
            const double ndcY = 1.0 - 2.0 * mouseY / std::max(1, screenHeight);
            const double cy = std::cos(cameraYaw), sy = std::sin(cameraYaw);
            const double cp = std::cos(cameraPitch), sp = std::sin(cameraPitch);
            const Vec3 eye{cameraDistance * cp * sy, cameraDistance * sp, cameraDistance * cp * cy};
            const Vec3 forward{-eye.x / cameraDistance, -eye.y / cameraDistance, -eye.z / cameraDistance};
            const Vec3 right{cy, 0.0, -sy};
            const Vec3 up{-sp * sy, cp, -sp * cy};
            const Vec3 ray = normalize(forward + right * (ndcX * aspect * halfHeight) + up * (ndcY * halfHeight));
            if (std::abs(ray.y) > 0.0001)
            {
                const double distanceToPlane = -eye.y / ray.y;
                if (distanceToPlane > 0.0)
                {
                    const Vec3 position = eye + ray * distanceToPlane;
                    const bool blackHole = rightClick;
                    const double mass = blackHole ? 0.05 : 0.000001;
                    const double orbitRadius = std::max(0.1, std::sqrt(position.x * position.x + position.z * position.z));
                    const double speed = std::sqrt(GRAVITY / orbitRadius);
                    addBody(position, {0.0, 0.0, speed}, mass, blackHole ? 22.0 : 6.0, blackHole);
                    std::cout << "Added body " << bodies.back().id << " at " << position.x << ", " << position.y << ", " << position.z << " AU\n";
                }
            }
        }
        previousLeftClick = leftClick;
        previousRightClick = rightClick;

        if (!paused)
        {
            std::vector<Vec3> acceleration(bodies.size(), {0, 0, 0});
            for (size_t i = 0; i < bodies.size(); ++i)
                for (size_t j = i + 1; j < bodies.size(); ++j)
                {
                    acceleration[i] += relativisticAcceleration(bodies[j], bodies[i]);
                    acceleration[j] += relativisticAcceleration(bodies[i], bodies[j]);
                }
            for (size_t i = 0; i < bodies.size(); ++i)
            {
                bodies[i].velocity += acceleration[i] * simulationStep;
                bodies[i].position += bodies[i].velocity * simulationStep;
            }
            simulationTime += simulationStep;
            for (size_t i = 0; i < bodies.size(); ++i)
                if (bodies[i].blackHole)
                    for (size_t j = 0; j < bodies.size();)
                    {
                        if (i == j)
                        {
                            ++j;
                            continue;
                        }
                        if (bodies[i].captureRadius > 0.0 && length(bodies[j].position - bodies[i].position) < bodies[i].captureRadius)
                        {
                            double oldMass = bodies[i].mass;
                            double newMass = oldMass + bodies[j].mass;
                            bodies[i].velocity = (bodies[i].velocity * oldMass + bodies[j].velocity * bodies[j].mass) * (1.0 / newMass);
                            bodies[i].mass = newMass;
                            bodies.erase(bodies.begin() + j);
                            if (j < i)
                                --i;
                        }
                        else
                            ++j;
                    }
            if (positionLog)
                for (const Body &body : bodies)
                    positionLog << simulationTime << ',' << body.id << ','
                                << body.position.x << ',' << body.position.y << ',' << body.position.z << ','
                                << body.mass << ',' << (body.blackHole ? 1 : 0) << '\n';
        }

        std::vector<float> vertices;
        for (const Body &body : bodies)
        {
            float r = body.blackHole ? 0.02f : (body.mass > 10 ? 1.0f : 0.35f);
            float g = body.blackHole ? 0.02f : (body.mass > 10 ? 0.65f : 0.75f);
            float b = body.blackHole ? 0.02f : (body.mass > 10 ? 0.1f : 1.0f);
            vertices.insert(vertices.end(), {(float)body.position.x, (float)body.position.y, (float)body.position.z, r, g, b, (float)(body.blackHole ? 34 : body.radius)});
        }
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_DYNAMIC_DRAW);
        Mat4 projection = perspective(1.0f, (float)screenWidth / std::max(1, screenHeight), 0.01f, 100.0f);
        Mat4 view = cameraMatrix(cameraDistance, cameraYaw, cameraPitch);
        Mat4 mvp = multiply(projection, view);
        glClearColor(0.005f, 0.008f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(program);
        glUniformMatrix4fv(glGetUniformLocation(program, "uMvp"), 1, GL_FALSE, mvp.v);
        glBindVertexArray(vao);
        glDrawArrays(GL_POINTS, 0, (GLsizei)bodies.size());

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawHudPanel(hud, -0.98f, 0.80f, 0.62f, 0.38f);
        const char *status = paused ? "PAUSED" : "LIVE";
        drawHudText(hud, -0.96f, 0.90f, status, 0.90f, paused ? 1.0f : 0.55f, paused ? 0.7f : 0.9f, paused ? 0.45f : 0.18f, 1.0f);
        drawHudText(hud, -0.96f, 0.82f, "SPACE: PAUSE/RESUME", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        drawHudText(hud, -0.96f, 0.76f, "R: RELOAD DATA", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        drawHudText(hud, -0.96f, 0.70f, "ARROWS: ORBIT", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        drawHudText(hud, -0.96f, 0.64f, "+/-: ZOOM", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        drawHudText(hud, -0.96f, 0.58f, "LMB: ADD BODY", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        drawHudText(hud, -0.96f, 0.52f, "RMB: BLACK HOLE", 0.75f, 0.88f, 0.92f, 1.0f, 1.0f);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
