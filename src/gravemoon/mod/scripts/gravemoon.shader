// Grave Moon. The pictures are made by src/gravemoon/tools/make_assets.py

textures/gravemoon/sky
{
	qer_editorimage env/gravemoon_ft.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm sky
	q3map_lightRGB .55 .75 .62
	q3map_skyLight 190 3
	q3map_sun .8 .95 .8 170 246 34
	skyparms env/gravemoon - -
}

textures/gravemoon/candle
{
	qer_editorimage textures/gravemoon/candle.tga
	q3map_lightRGB .4 1 .3
	q3map_surfacelight 1500
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/gravemoon/candle.tga
	}
}

// Mould on the dead
gravemoon/rot
{
	{
		map textures/gravemoon/rot.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen lightingDiffuse
		tcMod scale 2 2
	}
}

// Skeletons glow a little
gravemoon/soul
{
	{
		map textures/gravemoon/soul.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll .05 .2
	}
}

gravemoon/eye
{
	cull none
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

gravemoon/dust
{
	cull none
	{
		map textures/gravemoon/dust.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// You can't leave over the walls, but shots can
textures/gravemoon/clip
{
	surfaceparm nodraw
	surfaceparm nolightmap
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm noimpact
	surfaceparm playerclip
}
