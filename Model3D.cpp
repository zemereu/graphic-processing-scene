#include "Model3D.hpp"
#include <map>
#include <tuple>
#include <glm/gtc/matrix_inverse.hpp>

namespace gps {
	static const GLenum TEXTURE_MAX_ANISOTROPY = 0x84FE;
	static const GLenum MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF;

	static void setTextureFiltering() {
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		GLfloat maxAnisotropy = 1.0f;
		glGetFloatv(MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy);
		if (glGetError() == GL_NO_ERROR && maxAnisotropy > 1.0f) {
			// anisotropic filtering: the ground stays sharp at grazing angles
			glTexParameterf(GL_TEXTURE_2D, TEXTURE_MAX_ANISOTROPY, glm::min(maxAnisotropy, 8.0f));
		}
	}

	// srgb = color texture (the GPU decodes it to linear); normal maps are read as they are
	static GLuint loadTextureImage(const char* file_name, bool srgb) {
		int x, y, n;
		unsigned char* image_data = stbi_load(file_name, &x, &y, &n, 4);
		if (!image_data) {
			fprintf(stderr, "ERROR: could not load %s\n", file_name);
			return 0;
		}
		int width_in_bytes = x * 4;
		for (int row = 0; row < y / 2; row++) {
			unsigned char* top = image_data + row * width_in_bytes;
			unsigned char* bottom = image_data + (y - row - 1) * width_in_bytes;
			for (int col = 0; col < width_in_bytes; col++) {
				std::swap(top[col], bottom[col]);
			}
		}
		GLuint textureID;
		glGenTextures(1, &textureID);
		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB_ALPHA : GL_RGBA8, x, y, 0, GL_RGBA, GL_UNSIGNED_BYTE, image_data);
		glGenerateMipmap(GL_TEXTURE_2D);
		setTextureFiltering();
		glBindTexture(GL_TEXTURE_2D, 0);
		stbi_image_free(image_data);
		return textureID;
	}

	// for the meshes without a normal map: one texel pointing straight out (no change)
	static Texture flatNormalTexture() {
		static Texture flat = { 0, "normalTexture", "<flat normal>" };
		if (flat.id == 0) {
			unsigned char texel[4] = { 128, 128, 255, 255 };
			glGenTextures(1, &flat.id);
			glBindTexture(GL_TEXTURE_2D, flat.id);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glBindTexture(GL_TEXTURE_2D, 0);
		}
		return flat;
	}

	// no specular map: white (nothing masked), so the sampler does not keep the previous mesh's map
	static Texture whiteSpecularTexture() {
		static Texture white = { 0, "specularTexture", "<white specular>" };
		if (white.id == 0) {
			unsigned char texel[4] = { 255, 255, 255, 255 };
			glGenTextures(1, &white.id);
			glBindTexture(GL_TEXTURE_2D, white.id);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, texel);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glBindTexture(GL_TEXTURE_2D, 0);
		}
		return white;
	}

	static bool has(const std::string& name, const char* word) {
		return name.find(word) != std::string::npos;
	}

	// roughness and metalness for the physically based shading: "Pr" / "Pm" in the .mtl when given, else
	// from the material's name (the models come from many places; their Ns / Ks were never meant for this)
	static void surfaceOf(const tinyobj::material_t& material, const std::string& name, float& roughness, float& metalness) {
		roughness = 0.8f;
		metalness = 0.0f;
		if (has(name, "glass") || has(name, "mirror")) { roughness = 0.05f; }
		else if (has(name, "chrome")) { roughness = 0.12f; metalness = 1.0f; }
		else if (has(name, "rim") || has(name, "metallic") || has(name, "alumin") || has(name, "bolts")) { roughness = 0.3f; metalness = 1.0f; }
		else if (has(name, "bronze") || has(name, "copper")) { roughness = 0.35f; metalness = 1.0f; }
		else if (has(name, "steel") || has(name, "metal")) { roughness = 0.45f; metalness = has(name, "green") || has(name, "roof") || has(name, "garage") ? 0.4f : 0.9f; }
		else if (has(name, "paintpaint") || has(name, "carbody") || has(name, "body")) { roughness = 0.28f; }   // car paint, varnished
		else if (has(name, "tire") || has(name, "tyre") || has(name, "rubber")) { roughness = 0.92f; }
		else if (has(name, "plastic") || has(name, "signal") || has(name, "light")) { roughness = 0.4f; }
		else if (has(name, "eyes")) { roughness = 0.15f; }
		else if (has(name, "skin") || has(name, "lips") || has(name, "hair")) { roughness = 0.55f; }
		else if (has(name, "asphalt") || has(name, "road")) { roughness = 0.82f; }
		else if (has(name, "plitka") || has(name, "tile")) { roughness = 0.45f; }
		else if (has(name, "concre") || has(name, "concra") || has(name, "panel") || has(name, "pnl") || has(name, "wall") ||
		         has(name, "roofing") || has(name, "krisha") || has(name, "brick") || has(name, "plaster")) { roughness = 0.88f; }
		else if (name.compare(0, 1, "p") == 0 && (has(name, "cobbl") || has(name, "hex") || has(name, "square") || has(name, "patterned"))) { roughness = 0.75f; }
		else if (has(name, "grass") || has(name, "flower") || has(name, "branch") || has(name, "leaf") || has(name, "leaves")) { roughness = 0.75f; }
		else if (has(name, "bark") || has(name, "wood") || has(name, "dirt")) { roughness = 0.9f; }
		else if (has(name, "paint")) { roughness = 0.65f; }
		else if (material.shininess > 60.0f) { roughness = 0.4f; }   // given as shiny
		if (material.roughness > 0.0f) roughness = material.roughness;
		if (material.metallic > 0.0f) metalness = material.metallic;
	}

	void Model3D::LoadModel(std::string fileName) {
		std::string basePath = fileName.substr(0, fileName.find_last_of('/')) + "/";
		ReadOBJ(fileName, basePath);
		// the conifers keep their needles in winter (season.glsl): firs, pines and the forest's billboards
		std::string file = fileName.substr(fileName.find_last_of('/') + 1);
		bool conifer = has(file, "fir") || has(file, "pine") || has(file, "noble") || file == "trees.obj";
		for (Mesh& m : meshes) m.evergreen = conifer;
	}

	void Model3D::LoadModel(std::string fileName, std::string basePath) { ReadOBJ(fileName, basePath); }

	void Model3D::Draw(const gps::Shader& shaderProgram, GLsizei instances) {
		for (int i = 0; i < meshes.size(); i++)
			meshes[i].Draw(shaderProgram, instances);
	}

	void Model3D::SetInstanceBuffer(GLuint buffer, size_t first) {
		for (Mesh& mesh : meshes) mesh.setInstanceBuffer(buffer, first);
	}

	void Model3D::ReadOBJ(std::string fileName, std::string basePath) {
		std::cout << "Loading : " << fileName << std::endl;
		tinyobj::attrib_t attrib;
		std::vector<tinyobj::shape_t> shapes;
		std::vector<tinyobj::material_t> materials;
		int materialId;

		std::string err;
		bool ret = tinyobj::LoadObj(&attrib, &shapes, &materials, &err, fileName.c_str(), basePath.c_str(), GL_TRUE);

		if (!err.empty()) {
			std::cerr << err << std::endl;
		}

		if (!ret) { exit(1); }

		std::cout << "# of shapes    : " << shapes.size() << std::endl;
		std::cout << "# of materials : " << materials.size() << std::endl;

		for (size_t s = 0; s < shapes.size(); s++) {
			std::vector<gps::Vertex> vertices;
			std::vector<GLuint> indices;
			std::vector<gps::Texture> textures;

			size_t index_offset = 0;
			for (size_t f = 0; f < shapes[s].mesh.num_face_vertices.size(); f++) {
				int fv = shapes[s].mesh.num_face_vertices[f];

				for (size_t v = 0; v < fv; v++) {
					tinyobj::index_t idx = shapes[s].mesh.indices[index_offset + v];

					float vx = attrib.vertices[3 * idx.vertex_index + 0];
					float vy = attrib.vertices[3 * idx.vertex_index + 1];
					float vz = attrib.vertices[3 * idx.vertex_index + 2];
					float nx = attrib.normals[3 * idx.normal_index + 0];
					float ny = attrib.normals[3 * idx.normal_index + 1];
					float nz = attrib.normals[3 * idx.normal_index + 2];
					float tx = 0.0f;
					float ty = 0.0f;

					if (idx.texcoord_index != -1) {
						tx = attrib.texcoords[2 * idx.texcoord_index + 0];
						ty = attrib.texcoords[2 * idx.texcoord_index + 1];
					}

					glm::vec3 vertexPosition(vx, vy, vz);
					glm::vec3 vertexNormal(nx, ny, nz);
					glm::vec2 vertexTexCoords(tx, ty);

					gps::Vertex currentVertex;
					currentVertex.Position = vertexPosition;
					currentVertex.Normal = vertexNormal;
					currentVertex.TexCoords = vertexTexCoords;

					vertices.push_back(currentVertex);

					indices.push_back((GLuint)(index_offset + v));
				}

				index_offset += fv;
			}

			size_t a = shapes[s].mesh.material_ids.size();

			if (a > 0 && materials.size() > 0) {
				materialId = shapes[s].mesh.material_ids[0];
				if (materialId != -1) {
					gps::Material currentMaterial;
					currentMaterial.ambient = glm::vec3(materials[materialId].ambient[0], materials[materialId].ambient[1], materials[materialId].ambient[2]);
					currentMaterial.diffuse = glm::vec3(materials[materialId].diffuse[0], materials[materialId].diffuse[1], materials[materialId].diffuse[2]);
					currentMaterial.specular = glm::vec3(materials[materialId].specular[0], materials[materialId].specular[1], materials[materialId].specular[2]);

					std::string ambientTexturePath = materials[materialId].ambient_texname;

					if (!ambientTexturePath.empty()) {
						gps::Texture currentTexture;
						currentTexture = LoadTexture(basePath + ambientTexturePath, "ambientTexture");
						textures.push_back(currentTexture);
					}

					std::string diffuseTexturePath = materials[materialId].diffuse_texname;

					if (!diffuseTexturePath.empty()) {
						gps::Texture currentTexture;
						currentTexture = LoadTexture(basePath + diffuseTexturePath, "diffuseTexture");
						textures.push_back(currentTexture);
					}

					std::string specularTexturePath = materials[materialId].specular_texname;

					if (!specularTexturePath.empty()) {
						gps::Texture currentTexture;
						currentTexture = LoadTexture(basePath + specularTexturePath, "specularTexture");
						textures.push_back(currentTexture);
					}

					std::string normalTexturePath = materials[materialId].bump_texname.empty()
						? materials[materialId].normal_texname : materials[materialId].bump_texname;

					if (!normalTexturePath.empty()) {
						textures.push_back(LoadTexture(basePath + normalTexturePath, "normalTexture"));
					}

					// "disp" in the .mtl: a height map (white = top) for the parallax occlusion mapping
					std::string heightTexturePath = materials[materialId].displacement_texname;
					if (!heightTexturePath.empty()) {
						textures.push_back(LoadTexture(basePath + heightTexturePath, "heightTexture"));
					}
				}
			}

			bool hasNormalMap = false, hasSpecularMap = false;
			for (const Texture& t : textures) {
				hasNormalMap = hasNormalMap || t.type == "normalTexture";
				hasSpecularMap = hasSpecularMap || t.type == "specularTexture";
			}
			if (!hasSpecularMap) {
				textures.push_back(whiteSpecularTexture());
			}
			if (!hasNormalMap) {
				textures.push_back(flatNormalTexture());
			}
			gps::Mesh mesh(vertices, indices, textures);
			for (const Texture& t : textures) mesh.parallax = mesh.parallax || t.type == "heightTexture";
			if (materialId >= 0 && materialId < (int)materials.size()) {
				std::string name = materials[materialId].name;
				for (char& c : name) c = (char)tolower(c);
				mesh.glass = name.find("glass") != std::string::npos;   // every model names its glass material "Glass"
				mesh.grass = name.find("grass") != std::string::npos;
				mesh.paint = name.size() >= 5 && name.compare(name.size() - 5, 5, "paint") == 0;
				mesh.interior = name == "windowlit";
				surfaceOf(materials[materialId], name, mesh.roughness, mesh.metalness);
				mesh.foliage = has(name, "branch") || has(name, "leaf") || has(name, "leaves") || has(name, "foliage") ||
				               has(name, "needle") || has(name, "bush") || has(name, "hedge") || has(name, "billboard") || mesh.grass;
				if (name == "gasphalt" || name == "groad" || name == "roadpaint") mesh.ground = 1;
				else if (name == "pconcrete" || name == "psquare" || name == "phex" || name == "ppatterned" ||
				         name.compare(0, 6, "pcobbl") == 0) mesh.ground = 2;
			}
			meshes.push_back(mesh);
		}
	}

	gps::Texture Model3D::LoadTexture(std::string path, std::string type) {
		for (int i = 0; i < loadedTextures.size(); i++) {
			if (loadedTextures[i].path == path) {
				return loadedTextures[i];
			}
		}

		gps::Texture currentTexture;
		currentTexture.id = (type == "normalTexture" || type == "heightTexture") ? loadTextureImage(path.c_str(), false) : ReadTextureFromFile(path.c_str());
		currentTexture.type = std::string(type);
		currentTexture.path = path;

		loadedTextures.push_back(currentTexture);

		return currentTexture;
	}

	GLuint Model3D::ReadTextureFromFile(const char* file_name) {
		return loadTextureImage(file_name, true);
	}

	// copies of models merged into one mesh per tile and material: far fewer draw calls
	void Model3D::BuildMerged(const std::vector<std::pair<const Model3D*, glm::mat4>>& copies, float tile) {
		struct Group { std::vector<Vertex> vertices; std::vector<GLuint> indices; std::vector<glm::vec4> bases; };
		std::map<std::tuple<int, int, const Model3D*, size_t>, Group> groups;
		std::map<const Model3D*, float> heights;
		for (const auto& copy : copies) {
			const glm::mat4& m = copy.second;
			glm::mat3 nm = glm::mat3(glm::inverseTranspose(m));
			int tx = (int)floor(m[3].x / tile), tz = (int)floor(m[3].z / tile);
			if (!heights.count(copy.first)) {
				float top = 0.0f;
				for (const Mesh& mesh : copy.first->meshes)
					for (const Vertex& v : mesh.vertices) top = glm::max(top, v.Position.y);
				heights[copy.first] = top;
			}
			// the wind needs to know which tree each vertex belongs to: its base and its height (world space)
			glm::vec4 base(glm::vec3(m[3]), heights[copy.first] * glm::length(glm::vec3(m[1])));
			for (size_t k = 0; k < copy.first->meshes.size(); k++) {
				const Mesh& src = copy.first->meshes[k];
				Group& g = groups[std::make_tuple(tx, tz, copy.first, k)];
				GLuint first = (GLuint)g.vertices.size();
				for (Vertex v : src.vertices) {
					v.Position = glm::vec3(m * glm::vec4(v.Position, 1.0f));
					v.Normal = glm::normalize(nm * v.Normal);
					g.vertices.push_back(v);
					g.bases.push_back(base);
				}
				for (GLuint i : src.indices) g.indices.push_back(first + i);
			}
		}
		for (auto& g : groups) {
			const Mesh& src = std::get<2>(g.first)->meshes[std::get<3>(g.first)];
			if (g.second.indices.empty()) continue;
			Mesh mesh(g.second.vertices, g.second.indices, src.textures);
			mesh.setTreeBases(g.second.bases);
			mesh.glass = src.glass;
			mesh.grass = src.grass;
			mesh.ground = src.ground;
			mesh.paint = src.paint;
			mesh.interior = src.interior;
			mesh.parallax = src.parallax;
			mesh.roughness = src.roughness;
			mesh.foliage = src.foliage;
			mesh.evergreen = src.evergreen;
			mesh.metalness = src.metalness;
			meshes.push_back(mesh);
		}
	}

	std::vector<BoundingBox> Model3D::GetMeshBounds() {

		std::vector<BoundingBox> bounds;
		for (size_t i = 0; i < meshes.size(); i++) {

			if (meshes[i].vertices.empty()) {   // inverted: never drawn, but the indices still match the meshes
				bounds.push_back({ glm::vec3(1.0f), glm::vec3(-1.0f) });
				continue;
			}
			BoundingBox box = { meshes[i].vertices[0].Position, meshes[i].vertices[0].Position };
			for (const Vertex& v : meshes[i].vertices) {
				box.min = glm::min(box.min, v.Position);
				box.max = glm::max(box.max, v.Position);
			}
			bounds.push_back(box);
		}
		return bounds;
	}

	void Model3D::DrawMeshes(const gps::Shader& shaderProgram, const std::vector<bool>& visible) {
		for (size_t i = 0; i < meshes.size() && i < visible.size(); i++) {
			if (visible[i]) meshes[i].Draw(shaderProgram);
		}
	}

	Model3D::~Model3D() {

		for (size_t i = 0; i < loadedTextures.size(); i++) {
			glDeleteTextures(1, &loadedTextures.at(i).id);
		}

		for (size_t i = 0; i < meshes.size(); i++) {
			GLuint VBO = meshes.at(i).getBuffers().VBO;
			GLuint EBO = meshes.at(i).getBuffers().EBO;
			GLuint VAO = meshes.at(i).getBuffers().VAO;
			glDeleteBuffers(1, &VBO);
			glDeleteBuffers(1, &EBO);
			glDeleteVertexArrays(1, &VAO);
		}
	}
}
