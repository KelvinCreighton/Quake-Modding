// Shaders (materials) used by the minimods code.
// Only textures that ship with Quake 3 are used, so nothing extra is needed.

// Antigravity gun: green shimmer drawn over a player whose gravity is flipped
minimods/antigravShell
{
	deformVertexes wave 100 sin 3 0 0 0
	{
		map textures/effects/envmapbfg.tga
		blendfunc GL_ONE GL_ONE
		tcGen environment
		tcMod rotate 30
		tcMod scroll 1 .1
	}
}

// MIRV launcher: orange shimmer on the gun, the pickup and the rocket
minimods/mirvGlow
{
	deformVertexes wave 100 sin 0.5 0 0 0
	{
		map textures/effects/envmapyel.tga
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 1.0 0.45 0.1 )
		tcGen environment
		tcMod rotate 30
		tcMod scroll 1 .1
	}
}

// Pink "no fall damage" surface for map landing pads (mm_end4)
textures/minimods/nofalldamage
{
	qer_editorimage textures/minimods/nofalldamage.tga
	surfaceparm nodamage
	q3map_surfacelight 60
	q3map_lightimage textures/minimods/nofalldamage.tga
	{
		map textures/minimods/nofalldamage.tga
		rgbGen identity
	}
	{
		map $lightmap
		rgbGen identity
		blendfunc gl_dst_color gl_zero
	}
	{
		map textures/minimods/nofalldamage.tga
		blendfunc gl_one gl_one
		rgbGen wave sin 0.25 0.15 0 0.5
	}
}
