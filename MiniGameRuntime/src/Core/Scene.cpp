#include <vector>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <random>
#include <system_error>

#include "Core/Scene.h"
#include "Components/TransformComponent.h"
#include "Components/VelocityComponent.h"
#include "Components/AABBComponent.h"
#include "Math/Vec2.h"
#include "Components/SpriteComponent.h"

void Scene::Initialize() {
	player = world.CreateEntity();
	world.AddTransform(player, TransformComponent{Vec2{0.0f, -0.8f}});
	world.AddAABB(player, AABBComponent{ 0.30f, 0.40f });
	world.AddVelocity(player, VelocityComponent{ Vec2{0.0f, 0.0f} });
	world.AddSprite(player, SpriteComponent{ Vec2{0.30f, 0.40f} });

	//wall = world.CreateEntity();
	//world.AddTransform(wall, TransformComponent{ Vec2{0.5f, 0.0f} });
	//world.AddAABB(wall, AABBComponent{ 0.2f, 0.6f });
	//world.AddSprite(wall, SpriteComponent{ Vec2{0.2f, 0.6f} });

	//Entity movingMarker = world.CreateEntity();
	//world.AddTransform(movingMarker, TransformComponent{ Vec2{-0.65f, 0.45f} });
	//world.AddVelocity(movingMarker, VelocityComponent{ Vec2{0.12f, 0.0f} });
	//world.AddSprite(movingMarker, SpriteComponent{ Vec2{0.14f, 0.14f} });

	SpawnCollectible();
}

void Scene::SpawnCollectible() {
	if (collectible != INVALID_ENTITY) {
		return;
	}

	// 创建随机数生成器
	static std::random_device seed;
	static std::mt19937 generator(seed());

	// 设置随机数（金币）分布范围
	std::uniform_real_distribution<float> distribution(-0.8f, 0.8f);

	float randomX = distribution(generator);

	// 创建金币
	collectible = world.CreateEntity();

	world.AddTransform(collectible, TransformComponent{ Vec2{randomX, 0.9f} });
	world.AddAABB(collectible, AABBComponent{ 0.10f, 0.133333f });
	world.AddVelocity(collectible, VelocityComponent{ Vec2{0.0f, -0.4f} });
	world.AddSprite(collectible, SpriteComponent{ Vec2{0.10f, 0.133333f} });
}

void Scene::DestroyEntity(Entity entity) {
	if (entity == INVALID_ENTITY) {
		return;
	}

	world.DestroyEntity(entity);

	if (player == entity) { // 如果被销毁的是玩家，就把Scene记录的玩家ID改回无效值
		player = INVALID_ENTITY;
	}

	if (wall == entity) {
		wall = INVALID_ENTITY;
	}

	if (collectible == entity) {
		collectible = INVALID_ENTITY;
	}
}

void Scene::Reset() {
	world.Clear();
	player = INVALID_ENTITY;
	wall = INVALID_ENTITY;
	collectible = INVALID_ENTITY;

	score = 0;
	lives = 3;

	Initialize();
}

bool Scene::IsGameOver() const {
	return lives <= 0;
}

bool Scene::Save(const std::filesystem::path& path) {
	if (!world.HasTransform(player)) {
		return false;
	}

	const Vec2& position = world.GetTransform(player).position;
	if (!std::isfinite(position.x) || !std::isfinite(position.y) || score < 0 || lives < 0 || lives > 3) {
		return false;
	}

	std::filesystem::path tempPath = path;
	tempPath += ".tmp";
	std::ofstream file(tempPath);
	if (!file) {
		return false;
	}

	file.imbue(std::locale::classic());
	file << std::setprecision(std::numeric_limits<float>::max_digits10)
		<< '[' << position.x
		<< ", " << position.y
		<< ", " << score
		<< ", " << lives
		<< "]\n";
	file.close();

	std::error_code error;
	if (file) {
		std::filesystem::rename(tempPath, path, error);
		if (!error) {
			return true;
		}
	}

	std::filesystem::remove(tempPath, error);
	return false;
}

bool Scene::Load(const std::filesystem::path& path) {
	std::ifstream file(path);
	file.imbue(std::locale::classic());

	Vec2 position{};
	int loadedScore = 0;
	int loadedLives = 3;
	char openBracket{}, firstComma{}, secondComma{}, closeBracket{};
	if (!(file >> openBracket >> position.x >> firstComma
		>> position.y >> secondComma >> loadedScore >> closeBracket)) {
		return false;
	}

	if (closeBracket == ',') {
		if (!(file >> loadedLives >> closeBracket)) {
			return false;
		}
	}

	file >> std::ws;
	const bool validFormat = openBracket == '[' && firstComma == ',' &&
		secondComma == ',' && closeBracket == ']' &&
		file.eof() && !file.bad();
	const bool validPosition = std::isfinite(position.x) && std::isfinite(position.y);
	const bool validScore = loadedScore >= 0;
	const bool validLives = loadedLives >= 0 && loadedLives <= 3;
	if (!validFormat || !validPosition ||
		!validScore || !validLives) {
		return false;
	}

	Reset();

	world.GetTransform(player).position.x = position.x;

	score = loadedScore;
	lives = loadedLives;

	if (IsGameOver()) {
		DestroyEntity(collectible);
	}

	return true;
}