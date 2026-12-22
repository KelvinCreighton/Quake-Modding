// Map Creator (minimods): shaders for the blocks you build in the game.
// Block textures are Quake 3's own, used by name from pak0.pk3; the game
// colours them per face (rgbGen vertex). See src/ioq3/code/game/bg_mc.c.
// Blocks are drawn from both sides (cull none) so the corner order of a face doesn't matter.

minimods/mc_tile
{
	qer_editorimage textures/minimods/mc_tile.tga
	cull none
	{
		map textures/minimods/mc_tile.tga
		rgbGen vertex
	}
}

minimods/mc_bigstone
{
	qer_editorimage textures/gothic_floor/largerblock3b.jpg
	cull none
	{
		map textures/gothic_floor/largerblock3b.jpg
		rgbGen vertex
	}
}

minimods/mc_bluemetal
{
	qer_editorimage textures/base_wall/bluemetal2.jpg
	cull none
	{
		map textures/base_wall/bluemetal2.jpg
		rgbGen vertex
	}
}

minimods/mc_bridge
{
	qer_editorimage textures/base_floor/metalbridge06.jpg
	cull none
	{
		map textures/base_floor/metalbridge06.jpg
		rgbGen vertex
	}
}

minimods/mc_castle
{
	qer_editorimage textures/gothic_block/blocks17.jpg
	cull none
	{
		map textures/gothic_block/blocks17.jpg
		rgbGen vertex
	}
}

minimods/mc_circuits
{
	qer_editorimage textures/base_wall/metalfloor_wall_10.jpg
	cull none
	{
		map textures/base_wall/metalfloor_wall_10.jpg
		rgbGen vertex
	}
}

minimods/mc_concrete
{
	qer_editorimage textures/base_floor/concrete.jpg
	cull none
	{
		map textures/base_floor/concrete.jpg
		rgbGen vertex
	}
}

minimods/mc_darkstone
{
	qer_editorimage textures/gothic_block/blocks18c.jpg
	cull none
	{
		map textures/gothic_block/blocks18c.jpg
		rgbGen vertex
	}
}

minimods/mc_diamond
{
	qer_editorimage textures/base_floor/diamond2c.jpg
	cull none
	{
		map textures/base_floor/diamond2c.jpg
		rgbGen vertex
	}
}

minimods/mc_dirt
{
	qer_editorimage textures/organics/dirt.jpg
	cull none
	{
		map textures/organics/dirt.jpg
		rgbGen vertex
	}
}

minimods/mc_goldbrick
{
	qer_editorimage textures/gothic_wall/goldbrick.jpg
	cull none
	{
		map textures/gothic_wall/goldbrick.jpg
		rgbGen vertex
	}
}

minimods/mc_gothicmetal
{
	qer_editorimage textures/gothic_floor/xq1metalbig.jpg
	cull none
	{
		map textures/gothic_floor/xq1metalbig.jpg
		rgbGen vertex
	}
}

minimods/mc_grass
{
	qer_editorimage textures/organics/grass3.jpg
	cull none
	{
		map textures/organics/grass3.jpg
		rgbGen vertex
	}
}

minimods/mc_grate
{
	qer_editorimage textures/base_floor/hfloor3.jpg
	cull none
	{
		map textures/base_floor/hfloor3.jpg
		rgbGen vertex
	}
}

minimods/mc_iron
{
	qer_editorimage textures/gothic_wall/iron01_e.jpg
	cull none
	{
		map textures/gothic_wall/iron01_e.jpg
		rgbGen vertex
	}
}

minimods/mc_machinery
{
	qer_editorimage textures/base_wall/atech1_a.jpg
	cull none
	{
		map textures/base_wall/atech1_a.jpg
		rgbGen vertex
	}
}

minimods/mc_metalfloor
{
	qer_editorimage textures/base_floor/clang_floor.jpg
	cull none
	{
		map textures/base_floor/clang_floor.jpg
		rgbGen vertex
	}
}

minimods/mc_panel
{
	qer_editorimage textures/base_trim/panel01.jpg
	cull none
	{
		map textures/base_trim/panel01.jpg
		rgbGen vertex
	}
}

minimods/mc_pewter
{
	qer_editorimage textures/base_trim/pewter.jpg
	cull none
	{
		map textures/base_trim/pewter.jpg
		rgbGen vertex
	}
}

minimods/mc_purpletile
{
	qer_editorimage textures/gothic_wall/purptileb.jpg
	cull none
	{
		map textures/gothic_wall/purptileb.jpg
		rgbGen vertex
	}
}

minimods/mc_rivets
{
	qer_editorimage textures/base_support/metal1_1.jpg
	cull none
	{
		map textures/base_support/metal1_1.jpg
		rgbGen vertex
	}
}

minimods/mc_rock
{
	qer_editorimage textures/stone/rockwall.jpg
	cull none
	{
		map textures/stone/rockwall.jpg
		rgbGen vertex
	}
}

minimods/mc_rust
{
	qer_editorimage textures/base_trim/deeprust.jpg
	cull none
	{
		map textures/base_trim/deeprust.jpg
		rgbGen vertex
	}
}

minimods/mc_steel
{
	qer_editorimage textures/base_floor/metfloor1.jpg
	cull none
	{
		map textures/base_floor/metfloor1.jpg
		rgbGen vertex
	}
}

minimods/mc_stoneblocks
{
	qer_editorimage textures/gothic_block/blocks15.jpg
	cull none
	{
		map textures/gothic_block/blocks15.jpg
		rgbGen vertex
	}
}

minimods/mc_techpanel
{
	qer_editorimage textures/base_wall/basewall01.jpg
	cull none
	{
		map textures/base_wall/basewall01.jpg
		rgbGen vertex
	}
}

minimods/mc_tiles
{
	qer_editorimage textures/base_floor/tilefloor7.jpg
	cull none
	{
		map textures/base_floor/tilefloor7.jpg
		rgbGen vertex
	}
}

minimods/mc_wood
{
	qer_editorimage textures/gothic_ceiling/woodceiling1a.jpg
	cull none
	{
		map textures/gothic_ceiling/woodceiling1a.jpg
		rgbGen vertex
	}
}

// see-through boxes: where the next block goes, what you're aiming at, spawn points
minimods/mc_ghost
{
	cull none
	nopicmip
	{
		map $whiteimage
		blendfunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// glowing top of jump pad blocks
minimods/mc_pad
{
	cull none
	nopicmip
	polygonOffset
	{
		map textures/minimods/mc_pad.tga
		blendfunc GL_ONE GL_ONE
		rgbGen wave sin 0.75 0.25 0 1.2
	}
}

// pink glow on top of no-fall-damage blocks
minimods/mc_bounce
{
	cull none
	nopicmip
	polygonOffset
	{
		map textures/minimods/nofalldamage.tga
		blendfunc GL_ONE GL_ONE
		rgbGen wave sin 0.35 0.15 0 0.5
	}
}
