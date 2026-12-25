// The skull lights that repair the map (cg_skull.c). The same as id's, but the game
// moves them, not the shader.

minimods/skull/bot_lamp
{
	cull front
	{
		map models/mapobjects/lamps/bot_lamp.tga
		rgbGen vertex
	}
}

minimods/skull/bot_lamp2
{
	cull front
	{
		map models/mapobjects/lamps/bot_lamp2.tga
		rgbGen vertex
	}
}

minimods/skull/bot_wing
{
	cull disable
	{
		map models/mapobjects/lamps/bot_wing.tga
		alphaFunc GE128
		depthWrite
		rgbGen vertex
	}
}

minimods/skull/bot_flare
{
	cull disable
	{
		clampmap models/mapobjects/lamps/bot_flare.tga
		blendFunc GL_ONE GL_ONE
		tcMod rotate 20
	}
}

minimods/skull/bot_flare2
{
	cull disable
	{
		map models/mapobjects/lamps/bot_flare2.tga
		blendFunc GL_ONE GL_ONE
	}
}

minimods/skullLaser
{
	cull disable
	{
		map gfx/misc/railcorethin_mono.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
		tcMod scroll -3 0
	}
}

minimods/skullEye
{
	cull disable
	{
		clampmap gfx/misc/flare.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

// on a piece that was just repaired
minimods/mendGlow
{
	cull disable
	{
		map $whiteimage
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
