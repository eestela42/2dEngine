#version 450 core

// One triangle bigger than the screen, there is no buffer to give

out vec2 place;		// 0..1 on the screen

void main()
{
	place = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(place * 2.0 - 1.0, 0.0, 1.0);
}
