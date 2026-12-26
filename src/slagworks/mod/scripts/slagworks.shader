// Slag Works. The pictures are made by src/slagworks/tools/make_assets.py

// Conveyor belts. How fast the picture moves = speed / 128 (see src/slagworks/maps/slag_works.py)
textures/slagworks/belt_east
{
	qer_editorimage textures/slagworks/belt.tga
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/belt.tga
		blendFunc GL_DST_COLOR GL_ZERO
		tcMod scroll -1.5625 0
		rgbGen identity
	}
}

textures/slagworks/belt_west
{
	qer_editorimage textures/slagworks/belt.tga
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/belt.tga
		blendFunc GL_DST_COLOR GL_ZERO
		tcMod scale -1 1
		tcMod scroll -1.5625 0
		rgbGen identity
	}
}

textures/slagworks/hazard
{
	qer_editorimage textures/slagworks/hazard.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/hazard.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

// Solid: the inside of a furnace
textures/slagworks/glow
{
	qer_editorimage textures/slagworks/molten.tga
	q3map_lightimage textures/slagworks/molten.tga
	q3map_surfacelight 2500
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map textures/slagworks/molten.tga
		tcMod turb 0 .08 0 .12
		tcMod scroll .01 .02
	}
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale .7 .7
		tcMod scroll -.02 .01
		rgbGen wave sin .3 .15 0 .4
	}
}

// Not solid: what you swim in, for as long as you last
textures/slagworks/molten
{
	qer_editorimage textures/slagworks/molten.tga
	q3map_lightimage textures/slagworks/molten.tga
	q3map_globaltexture
	q3map_surfacelight 1300
	surfaceparm trans
	surfaceparm noimpact
	surfaceparm lava
	surfaceparm nolightmap
	cull disable
	tesssize 128
	deformVertexes wave 100 sin 2 2 .1 0.12
	{
		map textures/slagworks/molten.tga
		tcMod scale .5 .5
		tcMod turb 0 .15 0 .07
	}
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale .35 .35
		tcMod scroll .02 .013
		rgbGen wave sin .25 .1 0 .3
	}
}

// It comes down out of a ladle
textures/slagworks/pour
{
	qer_editorimage textures/slagworks/pour.tga
	surfaceparm trans
	surfaceparm noimpact
	surfaceparm lava
	surfaceparm nolightmap
	cull disable
	{
		map textures/slagworks/pour.tga
		tcMod scroll 0 -2.5
	}
	{
		map textures/slagworks/pour.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 2 .7
		tcMod scroll .1 -3.4
		rgbGen wave sin .35 .1 0 2
	}
}
