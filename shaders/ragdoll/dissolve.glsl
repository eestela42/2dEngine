// same value for a whole texel, so things dissolve pixel by pixel
float noise(vec2 texel)
{
	return fract(sin(dot(texel, vec2(12.9898, 78.233))) * 43758.5453);
}

// a hole of the texture, or a pixel already gone. fade: 0 whole, 1 gone
bool is_gone(sampler2D image, vec2 uv, float fade)
{
	return texture(image, uv).a < 0.5 || noise(floor(uv * vec2(textureSize(image, 0)))) < fade;
}
