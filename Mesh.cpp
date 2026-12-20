#include "Mesh.hpp"
namespace gps {

	Mesh::Mesh(std::vector<Vertex> vertices, std::vector<GLuint> indices, std::vector<Texture> textures) {
		this->vertices = vertices;
		this->indices = indices;
		this->textures = textures;

		this->setupMesh();
	}

	Buffers Mesh::getBuffers() {
	    return this->buffers;
	}

	// binds the textures (the uniform name is the texture type) and draws the mesh
	void Mesh::Draw(const gps::Shader& shader, GLsizei instances)	{
		GLuint program = shader.shaderProgram;
		glUseProgram(program);

		for (GLuint i = 0; i < textures.size(); i++) {
			glActiveTexture(GL_TEXTURE0 + i);
			glUniform1i(Shader::location(program, this->textures[i].type), i);
			glBindTexture(GL_TEXTURE_2D, this->textures[i].id);
		}

		struct Flags { int glass = -1, grass = -1, paint = -1, ground = -1, interior = -1, parallax = -1, foliage = -1, evergreen = -1; float roughness = -1.0f, metalness = -1.0f; };
		static std::unordered_map<GLuint, Flags> sent;
		Flags& last = sent[program];
		if (last.glass != (int)glass) { glUniform1i(Shader::location(program, "glass"), glass); last.glass = glass; }
		if (last.grass != (int)grass) { glUniform1i(Shader::location(program, "grass"), grass); last.grass = grass; }
		if (last.paint != (int)paint) { glUniform1i(Shader::location(program, "paint"), paint); last.paint = paint; }
		if (last.interior != (int)interior) { glUniform1i(Shader::location(program, "interior"), interior); last.interior = interior; }
		if (last.parallax != (int)parallax) { glUniform1i(Shader::location(program, "parallax"), parallax); last.parallax = parallax; }
		if (last.foliage != (int)foliage) { glUniform1i(Shader::location(program, "foliage"), foliage); last.foliage = foliage; }
		if (last.evergreen != (int)evergreen) { glUniform1i(Shader::location(program, "evergreen"), evergreen); last.evergreen = evergreen; }
		if (last.roughness != roughness) { glUniform1f(Shader::location(program, "materialRoughness"), roughness); last.roughness = roughness; }
		if (last.metalness != metalness) { glUniform1f(Shader::location(program, "materialMetalness"), metalness); last.metalness = metalness; }
		if (last.ground != (int)ground) { glUniform1i(Shader::location(program, "groundUse"), ground); last.ground = ground; }
		drawCalls++;
		glBindVertexArray(this->buffers.VAO);
		if (instances > 0) glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)this->indices.size(), GL_UNSIGNED_INT, 0, instances);
		else glDrawElements(GL_TRIANGLES, (GLsizei)this->indices.size(), GL_UNSIGNED_INT, 0);
		glBindVertexArray(0);

        for(GLuint i = 0; i < this->textures.size(); i++) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, 0);
        }

    }

	// merged trees: the base (xyz) and the height (w) of the tree each vertex belongs to, attribute 3 (wind sway)
	void Mesh::setTreeBases(const std::vector<glm::vec4>& bases) {
		GLuint vbo;
		glGenBuffers(1, &vbo);
		glBindVertexArray(this->buffers.VAO);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, bases.size() * sizeof(glm::vec4), bases.data(), GL_STATIC_DRAW);
		glEnableVertexAttribArray(3);
		glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), (GLvoid*)0);
		glBindVertexArray(0);
	}

	// instanced drawing (the 3D trees): a model matrix per instance in attributes 4-7, from instance first on
	int Mesh::drawCalls = 0;

	// instanced drawing: per instance a model matrix (attributes 4-7) and a paint color (8), from instance first on
	void Mesh::setInstanceBuffer(GLuint buffer, size_t first) {
		const GLsizei stride = sizeof(glm::mat4) + sizeof(glm::vec4);
		glBindVertexArray(this->buffers.VAO);
		glBindBuffer(GL_ARRAY_BUFFER, buffer);
		for (GLuint column = 0; column < 5; column++) {
			glEnableVertexAttribArray(4 + column);
			glVertexAttribPointer(4 + column, 4, GL_FLOAT, GL_FALSE, stride,
				(GLvoid*)(first * stride + column * sizeof(glm::vec4)));
			glVertexAttribDivisor(4 + column, 1);
		}
		glBindVertexArray(0);
	}

	void Mesh::setupMesh() {
		glGenVertexArrays(1, &this->buffers.VAO);
		glGenBuffers(1, &this->buffers.VBO);
		glGenBuffers(1, &this->buffers.EBO);

		glBindVertexArray(this->buffers.VAO);
		glBindBuffer(GL_ARRAY_BUFFER, this->buffers.VBO);
		glBufferData(GL_ARRAY_BUFFER, this->vertices.size() * sizeof(Vertex), &this->vertices[0], GL_STATIC_DRAW);

		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, this->buffers.EBO);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, this->indices.size() * sizeof(GLuint), &this->indices[0], GL_STATIC_DRAW);

		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)0);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)offsetof(Vertex, Normal));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)offsetof(Vertex, TexCoords));

		glBindVertexArray(0);
	}
}
