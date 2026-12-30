#include <iostream>
#include <cmath>
#include <string>
#include <vector>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <algorithm>

#include <winsock2.h>
#include <glad/gl.h>
#include <SDL.h>

#include "Math/Vec2.h"

#include "Core/World.h"
#include "Common/Entity.h"
#include "Components/TransformComponent.h"
#include "Components/SpriteComponent.h"

#include "Components/VelocityComponent.h"
#include "Systems/CollisionSystem.h"

#include "Core/Scene.h"

#include "Systems/MovementSystem.h"
#include "Input/InputState.h"

#include "Systems/PlayerControlSystem.h"
#include "Resources/Texture2D.h"

#include "Resources/ShaderProgram.h"

constexpr int WINDOW_WIDTH = 800;
constexpr int WINDOW_HEIGHT = 600;

struct Mat4 {
    float values[16];
};

struct Sprite {
    Vec2 position;
    Vec2 scale;
    float rotationRadians;
    GLuint textureId;
};

struct Camera2D {
    Vec2 position;
};

struct Renderer { // 定义一个Renderer数据类型
    GLuint shaderProgram; // 保存当前使用的Shader Program编号
    GLuint modelMatrixLocation; // 保存Shader中 modelMatrix的Uniform位置
    GLuint viewMatrixLocation; // 保存Shader中 viewMatrix的Uniform位置
    GLuint vertexArrayObject; // 保存矩形VAO的编号 Renderer通过它知道如何读取顶点数据
    GLsizei indexCount; // 保存EBO中需要读取的索引数量 当前矩形有6个索引
};

Mat4 CreateModelMatrix(float positionX, float positionY, float rotationRadians, float scaleX, float scaleY)
{ // 控制X平移  控制Y平移  控制旋转  控制X缩放  控制Y缩放
    float cosine = std::cos(rotationRadians); // 进一步控制旋转
    float sine = std::sin(rotationRadians);

    Mat4 matrix{
        {
            cosine * scaleX,
            sine * scaleX,
            0.0f,
            0.0f,

            -sine * scaleY,
            cosine * scaleY,
            0.0f,
            0.0f,

            0.0f,
            0.0f,
            1.0f,
            0.0f,

            positionX,
            positionY,
            0.0f,
            1.0f
        }
    };

    return matrix;
}

void BeginScene(const Renderer& renderer, const Mat4& viewMatrix) {
    glUseProgram(renderer.shaderProgram);

    glUniformMatrix4fv(
        renderer.viewMatrixLocation,
        1,
        GL_FALSE,
        viewMatrix.values
    );

    glActiveTexture(GL_TEXTURE0);

    glBindVertexArray(renderer.vertexArrayObject);
}

void DrawSprite(
    const Renderer& renderer,
    const Sprite& sprite
) {
    Mat4 modelMatrix = CreateModelMatrix( // 创建模型矩阵
        sprite.position.x,
        sprite.position.y,
        sprite.rotationRadians,
        sprite.scale.x,
        sprite.scale.y
    );

    glUniformMatrix4fv( // 发送模型矩阵
        renderer.modelMatrixLocation,
        1,
        GL_FALSE,
        modelMatrix.values
    );

    glBindTexture( // 绑定纹理
        GL_TEXTURE_2D,
        sprite.textureId
    );

    glDrawElements( // 绘制
        GL_TRIANGLES,
        renderer.indexCount,
        GL_UNSIGNED_INT,
        nullptr
    );
}

void DrawEntity(const Renderer& renderer, World& world, Entity entity, GLuint textureId) { // World到Sprite的转换函数   
    // 提供绘制需要的Shader、Uniform、VAO和索引数量   提供实体的组件数据   指定要绘制哪个Entity ID   指定该实体使用哪张OpenGL纹理
    if (!world.HasTransform(entity) || !world.HasSprite(entity)) { // 位置和边界信息
        return;
    }

    const TransformComponent& transform = world.GetTransform(entity); // 根据Entity ID从World中取得位置组件
    const SpriteComponent& spriteComponent = world.GetSprite(entity);

    //const AABBComponent& aabb = world.GetAABB(entity);// 根据Entity ID取得AABB组件

    const Sprite sprite{ // 创建临时Sprite
        transform.position, // Sprite位置直接来自Transform
        spriteComponent.drawScale,
        0.0f, // 没有旋转
        textureId // 让这个临时Sprite使用传进来的纹理
    };

    DrawSprite(renderer, sprite); // 绘制函数
}

void EndScene() {
    glBindVertexArray(0); // 解除当前VAO绑定
    glUseProgram(0);
}

class PoseUdpReceiver {
public:
    PoseUdpReceiver() {
        WSADATA data{};
        const int startupResult = WSAStartup(MAKEWORD(2, 2), &data);
        if (startupResult != 0) {
            std::cerr << "[UDP] Startup failed " << startupResult << '\n';
            return;
        }
        winsockReady_ = true;

        const SOCKET handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (handle == INVALID_SOCKET) {
            std::cerr << "[UDP] Socket failed " << WSAGetLastError() << '\n';
            return;
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(5005);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        u_long nonblocking = 1;

        if (bind(handle, reinterpret_cast<const sockaddr*>(&address),
            sizeof(address)) == SOCKET_ERROR
            || ioctlsocket(handle, FIONBIO, &nonblocking) == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            closesocket(handle);
            std::cerr << "[UDP] Setup failed " << error << '\n';
            return;
        }

        socket_ = handle;
        std::cout << "[UDP] Listening on 127.0.0.1:5005\n";
    }

    ~PoseUdpReceiver() {
        if (socket_ != INVALID_SOCKET) {
            closesocket(socket_);
        }
        if (winsockReady_) {
            WSACleanup();
        }
    }

    PoseUdpReceiver(const PoseUdpReceiver&) = delete;
    PoseUdpReceiver& operator=(const PoseUdpReceiver&) = delete;

    bool TryReceive(std::string& packet) {
        if (socket_ == INVALID_SOCKET) {
            return false;
        }

        char buffer[1024];
        const int size = recvfrom(socket_, buffer, sizeof(buffer), 0, nullptr, nullptr);
        if (size == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error != WSAEWOULDBLOCK) {
                std::cerr << "[UDP] Receive failed " << error << '\n';
                if (error != WSAEMSGSIZE) {
                    closesocket(socket_);
                    socket_ = INVALID_SOCKET;
                }
            }
            return false;
        }

        packet.assign(buffer, static_cast<std::size_t>(size));
        return true;
    }

private:
    SOCKET socket_ = INVALID_SOCKET;
    bool winsockReady_ = false;
};

struct PoseSample {
    int timeMs;
    float wristX;
    bool valid;
};

int GetTimeGapMs(const PoseSample& earlier, const PoseSample& later) {
    return later.timeMs - earlier.timeMs;
}

bool TryGetSample(const std::vector<PoseSample>& samples, std::size_t index, PoseSample& result) {
    if (index < samples.size()) {
        result = samples[index];
        return true;
    }

    return false;
}

bool TryParsePoseSample(const std::string& line, PoseSample& result) {
    std::istringstream ss(line); // 创建一个输入流ss

    int timeMs{}; // 接收时间
    char comma1{}; // 接收第一个分隔符
    float wristX{}; // 接收小数
    char comma2{}; // 接收第二个分隔符
    int validFlag{}; // 接收有效标记 0或1

    if (!(ss >> timeMs >> comma1 >> wristX >> comma2 >> validFlag)) { // 每次读取一项，并按从左到右的顺序进行
        return false;
    }

    if (comma1 != ',' || comma2 != ',') {
        return false;
    }

    if (validFlag != 0 && validFlag != 1) {
        return false;
    }

    result.timeMs = timeMs;
    result.wristX = wristX;
    result.valid = (validFlag == 1); // 判断标记是不是1

    return true;
}

std::vector<PoseSample> LoadPoseSamples(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        std::cerr << "[Pose] Cannot open " << path << '\n';
        return {};
    }

    std::string line;
    if (!std::getline(file, line)) {
        std::cerr << "[Pose] Empty file\n";
        return {};
    }
    if (line.starts_with("\xEF\xBB\xBF")) {
        line.erase(0, 3);
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    if (line != "t_ms,wrist_x,valid") {
        std::cerr << "[Pose] Invalid CSV header\n";
        return {};
    }

    std::vector<PoseSample> samples;

    while (std::getline(file, line)) {
        PoseSample sample{};

        if (TryParsePoseSample(line, sample)) {
            samples.push_back(sample);
        }
    }

    if (file.bad()) {
        std::cerr << "[Pose] Error reading " << path << '\n';
        return {};
    }
    if (samples.empty()) {
        std::cerr << "[Pose] No sample rows\n";
    }

    return samples;
}

// 按照时间选取样本 
const PoseSample* FindPoseSampleAt(const std::vector<PoseSample>& samples, double playbackMs) { // 姿态样本列表  播放时间
    constexpr double lastSampleDurationMs = 500.0f; // 最后一个样本在结束后还能"维持有效"500ms。超过这个时间就认为播放已结束

    if (samples.empty() || playbackMs >= samples.back().timeMs + lastSampleDurationMs) { // 播放时间已超过「最后样本时间 + 500ms」→ 播放已结束，没有可用的姿态
        return nullptr;
    }

    const PoseSample* current = nullptr;
    for (const PoseSample& sample : samples) {
        if (sample.timeMs > playbackMs) {
            break;
        }
        current = &sample;
    }

    return current;
}

float SmoothWristX(float previousX, float currentX) {
    constexpr float alpha = 0.5f;
    float difference = currentX - previousX;

    return previousX + difference * alpha;
}

Vec2 MapWristXToDirection(float wristX) {
    constexpr float leftEdge = 0.4f;
    constexpr float rightEdge = 0.6f;
    constexpr float fullSpeedDistance = 0.2f;

    if (wristX < leftEdge) {
        float distance = leftEdge - wristX;
        float strength = distance / fullSpeedDistance;
        strength = std::clamp(strength, 0.0f, 1.0f);

        return Vec2{ -strength, 0.0f };
    }

    if (wristX > rightEdge) {
        float distance = wristX - rightEdge;
        float strength = distance / fullSpeedDistance;
        strength = std::clamp(strength, 0.0f, 1.0f);

        return Vec2{ strength, 0.0f };
    }

    return Vec2{ 0.0f, 0.0f };
}

void ClampPosition(Vec2& position, const Vec2& center, const Vec2& half) {

    float limitX = 1.0f - half.x;
    float limitY = 1.0f - half.y;

    position.x = std::clamp(
        position.x,
        center.x - limitX,
        center.x + limitX
    );

    position.y = std::clamp(
        position.y,
        center.y - limitY,
        center.y + limitY
    );
}

int main(int argc, char* argv[])
{
    // ----------添加顶点着色器----------
const char* vertexShaderSource = R"glsl(
#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec2 textureCoordinate;

uniform mat4 modelMatrix;
uniform mat4 viewMatrix;

out vec3 vertexColor;
out vec2 textureUV;

void main()
{
    gl_Position = viewMatrix * modelMatrix * vec4(position, 1.0);

    vertexColor = color;
    textureUV = textureCoordinate;
}
)glsl";
    // #version 330 core   使用GLSL 3.30核心模式，与OpenGL 3.3对应
    // layout(location = 0) in vec3 position;   从VAO的属性位置0读取三个数 x、y、z
    // gl_Position = vec4(position, 1.0);   将输入位置设置为顶点最终位置  gl_Position 要求四个分量x、y、z、w  所以将vec3转换成vec4(position, 1.0)

    // ----------添加片段着色器----------
const char* fragmentShaderSource = R"glsl(
#version 330 core

in vec3 vertexColor;
in vec2 textureUV;

uniform sampler2D objectTexture;

out vec4 fragmentColor;

void main()
{
    fragmentColor = texture(objectTexture, textureUV);
}
)glsl";
    // out vec4 fragmentColor;   声明最终输出颜色
    // vec4(1.0, 0.5, 0.2, 1.0)  红 = 1.0，绿 = 0.5，蓝 = 0.2，透明度 = 1.0
    // R"glsl(... )glsl" 是C++原始字符串，使我们可以直接在C++中保存多行着色器代码
    // fragmentColor = texture(objectTexture, textureUV);  使用当前像素的UV坐标，从 objectTexture 中读取颜色    objectTexture指定从哪张纹理取样   textureUV指定取样位置

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cout
            << "SDL initialization failed: "
            << SDL_GetError()
            << std::endl;

        return 1;
    }

    // 要求SDL创建OpenGL 3.3核心模式上下文
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_MAJOR_VERSION,
        3
    );

    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_MINOR_VERSION,
        3
    );

    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK,
        SDL_GL_CONTEXT_PROFILE_CORE
    );

    SDL_GL_SetAttribute(
        SDL_GL_DOUBLEBUFFER,
        1
    );

    SDL_Window* window = SDL_CreateWindow(
        "MiniGameRuntime - OpenGL",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        WINDOW_WIDTH,
        WINDOW_HEIGHT,
        SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN // 表示这个窗口将用于 OpenGL 绘制
    );

    if (window == nullptr) {
        std::cout
            << "Window creation failed: "
            << SDL_GetError()
            << std::endl;

        SDL_Quit();
        return 1;
    }

    SDL_GLContext openGLContext = SDL_GL_CreateContext(window); // OpenGL与当前窗口之间的绘图环境和状态集合 没有 OpenGL 上下文，就不能在这个窗口中执行 OpenGL 绘制

    if (openGLContext == nullptr) {
        std::cout
            << "OpenGL context creation failed: "
            << SDL_GetError()
            << std::endl;

        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // 开启垂直同步
    if (SDL_GL_SetSwapInterval(1) != 0) {
        std::cout
            << "Warning: VSync could not be enabled: "
            << SDL_GetError()
            << std::endl;
    }

    int openGLVersion = gladLoadGL(
        reinterpret_cast<GLADloadfunc>(
            SDL_GL_GetProcAddress
            )
    );

    if (openGLVersion == 0) { 
        std::cout
            << "Failed to initialize GLAD!"
            << std::endl;

        SDL_GL_DeleteContext(openGLContext);
        SDL_DestroyWindow(window);
        SDL_Quit();

        return 1;
    }

    std::cout
        << "Loaded OpenGL "
        << GLAD_VERSION_MAJOR(openGLVersion)
        << "."
        << GLAD_VERSION_MINOR(openGLVersion)
        << std::endl;

    int exitCode = 1;

    if (ShaderProgram shader; shader.Build(vertexShaderSource, fragmentShaderSource)) {
        const GLuint shaderProgram = shader.GetId();

        // glGetUniformLocation在指定ShaderProgram中查找名为modelMatrix的变量，并返回它的位置编号是modelMatrixLocation类型
        GLint modelMatrixLocation = glGetUniformLocation(shaderProgram, "modelMatrix");  // 存在于顶点着色器中 uniform mat4 modelMatrix;
        // 检查是否找到
        if (modelMatrixLocation == -1) {
            std::cout << "Failed to find modelMatrix uniform!" << std::endl;
        }

        GLint viewMatrixLocation = glGetUniformLocation(shaderProgram, "viewMatrix"); // 查找viewMatrix的位置
        if (viewMatrixLocation == -1) {
            std::cout
                << "Failed to find viewMatrix uniform!"
                << std::endl;
        }

        // ----------删除单独的着色器对象----------
        /*glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);*/

        glViewport( // 告诉 OpenGL 最终图像应该输出到窗口中的哪块矩形区域
            0,
            0,
            WINDOW_WIDTH,
            WINDOW_HEIGHT
        );

        glEnable(GL_BLEND); // 启用颜色混合，允许当前片元的颜色与画面中已有的背景颜色混合

        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); // 这句规定混合比例(当前片元颜色乘以自己的Alpha, 背景颜色乘以 1−当前片元的Alpha)    最终颜色 = 当前颜色×Alpha + 背景颜色×(1 − Alpha)

        constexpr float rectangleVertices[] = {
            // 位置：X      Y      Z    颜色：R   G   B   // UV
            -0.5f, -0.35f, 0.0f, 1.0, 0.0f, 0.0f, 0.0f, 0.0f,  // 0: 左下  红
            0.5f, -0.35f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f,  // 1: 右下  绿
            0.5f, 0.35f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f,   // 2: 右上  蓝
            -0.5f, 0.35f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f   // 3: 左上  黄
        };

        const std::string texturePath = std::string(MGR_ASSET_DIR) + "test.png";

        if (Texture2D texture; texture.LoadFromFile(texturePath)) {

            // constexpr float moveStep = 0.1f; //定义一个编译时常量 moveStep，值为 0.1f，用于表示每次执行移动更新时增加或减少多少
            constexpr float moveSpeed = 0.8f;
            constexpr float rotationSpeed = 1.0f;

            // 创建Camera
            Camera2D camera{
                Vec2{0.0f, 0.0f}
            };

            constexpr float cameraSpeed = 0.6f;

            // 索引数组 索引中的数字表示 使用的是第几个顶点
            constexpr GLuint rectangleIndices[] = {
                0, 1, 2, // 第一个三角形
                0, 2, 3  // 第二个三角形
            };

            // 计算索引数量 8
            constexpr GLsizei indexCount = static_cast<GLsizei>(sizeof(rectangleIndices) / sizeof(rectangleIndices[0]));

            constexpr int valuesPerVertex = 8;

            constexpr GLsizei vertexStride = valuesPerVertex * sizeof(float); // 从当前顶点开头到移动到下一个顶点开头需要跨过多少字节

            constexpr GLsizei vertexCount =
                static_cast<GLsizei>(
                    sizeof(rectangleVertices) /
                    sizeof(rectangleVertices[0]) /
                    valuesPerVertex
                    );

            GLint textureLocation = glGetUniformLocation(shaderProgram, "objectTexture");

            glUseProgram(shaderProgram);
            glUniform1i(textureLocation, 0);

            // GLuint：OpenGL 用来表示对象编号的类型
            GLuint vertexArrayObject = 0; // VAO:记录“顶点数据应该怎样读取”的配置
            GLuint vertexBufferObject = 0; // VBO:显卡中的一块缓冲区，真正保存顶点数据 
            GLuint elementBufferObject = 0; // 创建EBO

            // 生成3个OpenGL对象
            glGenVertexArrays(1, &vertexArrayObject); // VAO顶点数据读取规则
            glGenBuffers(1, &vertexBufferObject); // 4个顶点的坐标数据
            glGenBuffers(1, &elementBufferObject); // 组成三角形的顶点编号

            // 绑定并上传数据
            // 选择VAO
            glBindVertexArray(vertexArrayObject);
            // 把顶点坐标上传到VBO
            glBindBuffer(GL_ARRAY_BUFFER, vertexBufferObject);

            glBufferData(
                GL_ARRAY_BUFFER, // 操作哪个绑定目标上的缓冲区
                sizeof(rectangleVertices), // 数据有多少字节
                rectangleVertices, // 从哪里读取原始数据
                GL_STATIC_DRAW  // 预计如何使用这些数据
            );

            glVertexAttribPointer(
                0,                  // 对应着色器的 location = 0
                3,                  // X、Y、Z
                GL_FLOAT,
                GL_FALSE,
                vertexStride,
                nullptr             // 从每个顶点的第0字节开始
            );
            glEnableVertexAttribArray(0);

            // 顶点排列方式  告诉VAO如何读取VBO中的坐标
            glVertexAttribPointer(
                1, // 顶点属性位置 location = 1
                3, // 每个位置由x,y,z三个数构成
                GL_FLOAT, // 每个数都是float
                GL_FALSE, // 不进行归一化转换
                vertexStride, // 相邻两个顶点之间的字节距离
                reinterpret_cast<void*>(3 * sizeof(float))
            );
            glEnableVertexAttribArray(1);

            glVertexAttribPointer(
                2,
                2,
                GL_FLOAT,
                GL_FALSE,
                vertexStride,
                reinterpret_cast<void*>(6 * sizeof(float))
            );
            glEnableVertexAttribArray(2);

            // 将索引上传到EBO
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, elementBufferObject); // 将刚才创建的EBO绑定到GL_ELEMENT_ARRAY_BUFFER上

            glBufferData(
                GL_ELEMENT_ARRAY_BUFFER,
                sizeof(rectangleIndices),
                rectangleIndices,
                GL_STATIC_DRAW
            );

            // 解除绑定
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindVertexArray(0);

            // 输出对象编号
            std::cout << "VAO: " << vertexArrayObject << std::endl;
            std::cout << "VBO: " << vertexBufferObject << std::endl;
            std::cout << "EBO: " << elementBufferObject << std::endl;
            std::cout << "Rectangle vertex count: " << vertexCount << std::endl;
            std::cout << "Index count: " << indexCount << std::endl;
            std::cout << "Vertex count: " << vertexCount << std::endl;

            std::cout
                << "Triangle vertex count: "
                << vertexCount
                << std::endl;

            Renderer renderer{
                shaderProgram,
                modelMatrixLocation,
                viewMatrixLocation,
                vertexArrayObject,
                indexCount
            };

            Scene scene;
            scene.Initialize();

            const std::filesystem::path savePath = std::filesystem::absolute("scene_save.json");

            PlayerControlSystem playerControlSystem;
            MovementSystem movementSystem; // 创建移动系统对象
            CollisionSystem collisionSystem; // 创建碰撞系统

            bool running = true;
            bool isPaused = false;
            bool useSimulatedInput = true;
            bool simulatedWristValid = true;
            double playbackMs = 0.0;
            const PoseSample* lastLoggedSample = nullptr;

            const std::string posePath = std::string(MGR_ASSET_DIR) + "pose_samples.csv";
            const std::vector<PoseSample> poseSamples = LoadPoseSamples(posePath);

            PoseSample testSample{};

            if (TryParsePoseSample("2000,0.75,0", testSample)) {
                std::cout << "[Try] " << testSample.timeMs << ','
                    << testSample.wristX << ','
                    << (testSample.valid ? 1 : 0) << '\n';
            }
            else {
                std::cout << "[Try] No sample\n";
            }

            PoseSample first{ 0, 0.25, true };
            PoseSample second{ 500, 0.50f, true };

            std::cout << "[Gap] " << GetTimeGapMs(first, second) << " ms\n";

            PoseSample previousSample{};
			bool hasPreviousSample = false;

            if (!poseSamples.empty()) {
                std::cout << "[Pose] Loaded " << poseSamples.size() << " samples\n";

                for (const PoseSample& sample : poseSamples) {
                    if (hasPreviousSample) {
						std::cout << "[Gap] " << GetTimeGapMs(previousSample, sample) << " ms\n";
                    }

                    std::cout << sample.timeMs << ", " << sample.wristX << ", " << (sample.valid ? 1 : 0) << '\n';

                    previousSample = sample;
                    hasPreviousSample = true;
                }
            }

            // 添加计时器
            const Uint64 performanceFrequency = SDL_GetPerformanceFrequency(); // 计时器每秒计数多少次
            Uint64 previousCounter = SDL_GetPerformanceCounter(); // 取计数器当前的读数，保存到previousCounter，作为之后计算时间差的起点

            Uint64 statsStartCounter = previousCounter; // 保存本轮统计的起点
            int statsFrameCount = 0; // 记录从该起点开始完成的帧数

            PoseUdpReceiver poseReceiver;
            std::string packet;

            PoseSample livePose{}; // 保存最近一次收到的姿态数据
            Uint64 lastReceiveTime = 0; // 保存游戏最后一次收到可解析数据的时间

            while (running) {
                Uint64 currentCounter = SDL_GetPerformanceCounter(); // 取计数器当前的度数，保存到currentCounter，用于计算和previousCounter的差值
                float deltaTime = static_cast<float>(currentCounter - previousCounter) / static_cast<float>(performanceFrequency); // 计数差值 / 计数频率 = 具体经过时间

                previousCounter = currentCounter;

                const InputActions actions = ReadInputActions();

                if (actions.quitRequested) {
                    running = false;
                }

                if (!running) {
                    break;
                }

                for (int i = 0; i < 4; ++i) {
                    if (!poseReceiver.TryReceive(packet)) {
                        break;
                    }

                    PoseSample incoming{};

                    if (TryParsePoseSample(packet, incoming)) {
                        Uint64 now = SDL_GetTicks64();

                        bool canSmooth = livePose.valid && incoming.valid && now - lastReceiveTime < 300;

                        if (canSmooth) {
                            incoming.wristX = SmoothWristX(livePose.wristX, incoming.wristX);
                        }

                        livePose = incoming;
                        lastReceiveTime = now;

                        std::cout << "[UDP] " << packet << " | Smooth X = " << livePose.wristX << '\n';
                    }
                }

                if (actions.pauseRequested) { // 按下P，主循环切换状态
                    isPaused = !isPaused;
                    std::cout << (isPaused ? "[Game] Paused\n" : "[Game] Resumed\n");
                }

                if (actions.toggleInputModeRequested) {
                    useSimulatedInput = !useSimulatedInput;

                    std::cout << (useSimulatedInput ? "[Input] Live Pose\n" : "[Input] Keyboard\n");
                }

                if (actions.toggleSimulatedValidityRequested) {
                    simulatedWristValid = !simulatedWristValid;
                    std::cout << (simulatedWristValid ? "[Simulated input] Valid\n" : "[Simulated input] Invalid\n");
                }

                if (actions.resetRequested) {
                    Entity oldPlayer = scene.player;
                    scene.Reset();
                    camera.position = Vec2{ 0.0f, 0.0f };

                    std::cout << "[Scene] Reset | New player ID: " << scene.player
                        << " | Render count: " << scene.world.GetDrawableEntities().size()
                        << " | Score: " << scene.score
                        << " | Old player Transform remains: " << scene.world.HasTransform(oldPlayer)
                        << '\n';
                }

                if (actions.deletePlayerRequested && scene.player != INVALID_ENTITY) {
                    Entity removedEntity = scene.player;
                    scene.DestroyEntity(removedEntity);

                    std::cout << "[Scene] Player deleted | Player ID: " << scene.player
                        << " | Render count: " << scene.world.GetDrawableEntities().size()
                        << " | Transform remains: " << scene.world.HasTransform(removedEntity)
                        << " | Velocity remains: " << scene.world.HasVelocity(removedEntity)
                        << " | AABB remains: " << scene.world.HasAABB(removedEntity)
                        << '\n';
                }

                if (actions.loadRequested) {
                    if (scene.Load(savePath)) {
                        camera.position = Vec2{};
                        std::cout << "Loaded: " << savePath << " | Score: " << scene.score << '\n';
                    }
                    else {
                        std::cout << "Load failed: " << savePath << '\n';
                    }
                }
                else if (actions.saveRequested) {
                    const bool saved = scene.Save(savePath);
                    std::cout << (saved ? "Saved: " : "Save failed: ") << savePath << '\n';
                }

                const InputState input = ReadInputState();

                if (!isPaused) {
                    Vec2 playerDirection = input.playerDirection;

                    if (useSimulatedInput) {
                        playerDirection = Vec2{ 0.0f, 0.0f };

                        Uint64 currentTime = SDL_GetTicks64();

                        bool isFresh = currentTime - lastReceiveTime < 300;

                        if (livePose.valid && isFresh && simulatedWristValid) {
                            playerDirection = MapWristXToDirection(livePose.wristX);
                        }
                    }

                    playerControlSystem.Update(scene.world, scene.player, playerDirection, moveSpeed);

                    Vec2 previousPlayerPosition{};
                    if (scene.world.HasTransform(scene.player)) {
                        previousPlayerPosition = scene.world.GetTransform(scene.player).position;
                    }

                    movementSystem.Update(scene.world, deltaTime);

                    // 限制玩家的移动范围
                    if (scene.world.HasTransform(scene.player) &&
                        scene.world.HasAABB(scene.player)) {

                        Vec2& position = scene.world.GetTransform(scene.player).position;

                        const Vec2& half = scene.world.GetAABB(scene.player).halfExtents;

                        ClampPosition(position, camera.position, half);
                    }

                    collisionSystem.Update(scene.world);

                    if (collisionSystem.Overlaps(scene.world, scene.player, scene.wall)) {
                        scene.world.GetTransform(scene.player).position = previousPlayerPosition;
                    }

                    if (collisionSystem.Overlaps(scene.world, scene.player, scene.collectible)) {
                        scene.DestroyEntity(scene.collectible);
                        ++scene.score;
                        std::cout << "Score: " << scene.score << '\n';
                    }

                    camera.position.x += input.cameraDirection.x * cameraSpeed * deltaTime;
                    camera.position.y += input.cameraDirection.y * cameraSpeed * deltaTime;

                    if (scene.world.HasTransform(scene.player) &&
                        scene.world.HasAABB(scene.player)) {

                        const Vec2& position =
                            scene.world.GetTransform(scene.player).position;

                        const Vec2& half =
                            scene.world.GetAABB(scene.player).halfExtents;

                        ClampPosition(camera.position, position, half);
                    }
                }

                Mat4 viewMatrix = CreateModelMatrix(-camera.position.x, -camera.position.y, 0.0f, 1.0f, 1.0f);

                // 指定OpenGL清屏颜色 OpenGL颜色范围是：0.0 ～ 1.0  红、绿、蓝、透明度
                glClearColor(
                    0.12f,
                    0.12f,
                    0.18f,
                    1.0f
                );

                // 清除颜色缓冲区
                glClear(GL_COLOR_BUFFER_BIT);

                BeginScene(renderer, viewMatrix); // 选择Shader、发送Camera矩阵、选择纹理单元并绑定VAO

                for (Entity entity : scene.world.GetDrawableEntities()) { // 依次取出需要绘制的Entity ID
                    DrawEntity(renderer, scene.world, entity, texture.GetId());
                }

                EndScene();

                // 将OpenGL绘制结果显示到窗口
                SDL_GL_SwapWindow(window);

                ++statsFrameCount;
                const Uint64 statsNow = SDL_GetPerformanceCounter();
                const double elapsedSeconds =
                    static_cast<double>(statsNow - statsStartCounter) /
                    static_cast<double>(performanceFrequency);

                if (elapsedSeconds >= 1.0) {
                    const double fps = statsFrameCount / elapsedSeconds;
                    const double averageFrameMs = elapsedSeconds * 1000.0 / statsFrameCount;

                    const std::string title = std::format(
                        "MiniGameRuntime | FPS {:.1f} | Score {} | {} | {} | {}",
                        fps,
                        scene.score,
                        isPaused ? "Paused" : "Running",
                        useSimulatedInput ? "Live Pose" : "Keyboard",
                        SDL_GetKeyboardFocus() == window ? "Focused" : "No Focus"
                    );

                    SDL_SetWindowTitle(window, title.c_str());

                    statsStartCounter = statsNow;
                    statsFrameCount = 0;
                }
            }

            glBindVertexArray(0);
            glUseProgram(0);

            glDeleteBuffers(1, &elementBufferObject);
            glDeleteBuffers(1, &vertexBufferObject);
            glDeleteVertexArrays(1, &vertexArrayObject);

            exitCode = 0;
        } // if 结束，texture 在这里析构
    }

    SDL_GL_DeleteContext(openGLContext);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return exitCode;
}