// DejaVu Sans Mono rasterised at em 34 to 20 x 25 pixels, the units of a
// reading: '%', 'C' and the degree sign. The '%' is drawn after font_digits.cpp's
// digits at half their size, and the °C after font_large.cpp's at a quarter.
//
// Provenance: DejaVu Sans Mono 2.35, the copy matplotlib 3.11.2 ships,
// rasterised with Pillow 13.0.0. The same typeface as font.cpp.
//
//   Bitstream Vera Fonts Copyright (c) 2003 by Bitstream, Inc. All Rights
//   Reserved. Bitstream Vera is a trademark of Bitstream, Inc. DejaVu changes
//   are in public domain.
//
//   Permission is hereby granted, free of charge, to any person obtaining a
//   copy of the fonts accompanying this licence ("Fonts") and associated
//   documentation files (the "Font Software"), to reproduce and distribute the
//   Font Software, including without limitation the rights to use, copy, merge,
//   publish, distribute, and/or sell copies of the Font Software, and to permit
//   persons to whom the Font Software is furnished to do so, subject to the
//   condition that the above copyright and trademark notices and this permission
//   notice be included in all copies of one or more of the Font Software
//   typefaces. The Font Software is provided "as is", without warranty of any
//   kind.
//
// How to regenerate: font_reading.cpp's recipe, with these differences. (The
// same tools regenerate font_reading.cpp's table byte for byte.)
//
//   - The set is '%', 'C' and the degree sign (U+00B0), 3 glyphs in code order.
//     The degree sign is stored for 0x7F, FONT_DEGREE_SIGN, so one °C string
//     draws in this font too.
//   - The em is 34, half the digits' 67 rounded up, so the cell is the advance,
//     20 px (20.47 at em 34), and the ink box over the set, 25 rows. The
//     ink over the set spans x = 1..19.
//   - There is no decimal point, so every glyph advances the full cell.
//
// At this size the hinting gives the round 'C' no overshoot: it starts and ends
// on the rows a flat capital does. So all three glyphs start on the cell's top
// row, nothing reaches below the baseline, and the baseline is the cell's
// bottom edge, 25 rows down. The top row is the one the round digits start on
// in font_digits.cpp and font_large.cpp, so units drawn at the digits' y have
// their tops level with the digits'.
//
// The comment beside each row is the glyph itself, as in font.cpp.

#include "font.h"

const uint8_t FONT_DEJAVU_20X25[UNITS_GLYPHS * UNITS_ROW_BYTES * UNITS_HEIGHT] =
{
	// @0 '%' (20 pixels wide)
	0x0F, 0x80, 0x00, //     #####           
	0x1F, 0xC0, 0x00, //    #######          
	0x38, 0xE0, 0x00, //   ###   ###         
	0x70, 0x70, 0x00, //  ###     ###        
	0x60, 0x30, 0x00, //  ##       ##        
	0x60, 0x30, 0x00, //  ##       ##        
	0x60, 0x30, 0x00, //  ##       ##        
	0x70, 0x70, 0x00, //  ###     ###        
	0x38, 0xE0, 0x20, //   ###   ###       # 
	0x1F, 0xC1, 0xE0, //    #######     #### 
	0x0F, 0x87, 0xC0, //     #####    #####  
	0x00, 0x1E, 0x00, //            ####     
	0x00, 0xF8, 0x00, //         #####       
	0x03, 0xC0, 0x00, //       ####          
	0x1F, 0x0F, 0x80, //    #####    #####   
	0x38, 0x1F, 0xC0, //   ###      #######  
	0x20, 0x38, 0xE0, //   #       ###   ### 
	0x00, 0x70, 0x70, //          ###     ###
	0x00, 0x60, 0x30, //          ##       ##
	0x00, 0x60, 0x30, //          ##       ##
	0x00, 0x60, 0x30, //          ##       ##
	0x00, 0x70, 0x70, //          ###     ###
	0x00, 0x38, 0xE0, //           ###   ### 
	0x00, 0x1F, 0xC0, //            #######  
	0x00, 0x0F, 0x80, //             #####   

	// @75 'C' (20 pixels wide)
	0x00, 0x7E, 0x00, //          ######     
	0x01, 0xFF, 0x80, //        ##########   
	0x07, 0xFF, 0xC0, //      #############  
	0x07, 0x81, 0xC0, //      ####      ###  
	0x0F, 0x00, 0x40, //     ####         #  
	0x1E, 0x00, 0x00, //    ####             
	0x1C, 0x00, 0x00, //    ###              
	0x1C, 0x00, 0x00, //    ###              
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x38, 0x00, 0x00, //   ###               
	0x1C, 0x00, 0x00, //    ###              
	0x1C, 0x00, 0x00, //    ###              
	0x1E, 0x00, 0x00, //    ####             
	0x0F, 0x00, 0x40, //     ####         #  
	0x07, 0x81, 0xC0, //      ####      ###  
	0x07, 0xFF, 0xC0, //      #############  
	0x01, 0xFF, 0x80, //        ##########   
	0x00, 0x7E, 0x00, //          ######     

	// @150 '°' (20 pixels wide)
	0x00, 0xF8, 0x00, //         #####       
	0x01, 0xFC, 0x00, //        #######      
	0x03, 0x8E, 0x00, //       ###   ###     
	0x07, 0x07, 0x00, //      ###     ###    
	0x06, 0x03, 0x00, //      ##       ##    
	0x06, 0x03, 0x00, //      ##       ##    
	0x06, 0x03, 0x00, //      ##       ##    
	0x07, 0x07, 0x00, //      ###     ###    
	0x03, 0x8E, 0x00, //       ###   ###     
	0x01, 0xFC, 0x00, //        #######      
	0x00, 0xF8, 0x00, //         #####       
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
	0x00, 0x00, 0x00, //                     
};

// The characters the table carries, in table order, the degree sign last at
// FONT_DEGREE_SIGN's code.
static const char UNITS_CHARS[] = "%C\x7F";
static_assert(sizeof(UNITS_CHARS) - 1 == UNITS_GLYPHS,
              "UNITS_CHARS must list one character per glyph in FONT_DEJAVU_20X25");

const Font FONT_UNITS = {FONT_DEJAVU_20X25, UNITS_CHARS, nullptr,
                         UNITS_WIDTH, UNITS_HEIGHT, UNITS_ROW_BYTES,
                         UNITS_BASELINE};
