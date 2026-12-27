/*
	ENDIANAC.h

	Copyright (C) 2006 Bernd Schmidt, Paul C. Pratt

	You can redistribute this file and/or modify it under the terms
	of version 2 of the GNU General Public License as published by
	the Free Software Foundation.  You should have received a copy
	of the license along with this file; see the file COPYING.

	This file is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	license for more details.
*/

/*
	ENDIAN ACcess

	Deals with endian issues in memory access.

	This code is adapted from code in the Un*x Amiga Emulator by
	Bernd Schmidt, as found in vMac by Philip Cummins.
*/

#ifdef ENDIANAC_H
#error "header already included"
#else
#define ENDIANAC_H
#endif

#include <CNFUDALL.h>

#define do_get_mem_byte(a) ((ui3r)*((ui3b *)(a)))

#define do_get_mem_word( a ) __builtin_bswap16( *( ( ui4r* ) ( a ) ) )

LOCALINLINEFUNC ITCM_CODE ARM_CODE ui5r do_get_mem_long( ui3p a ) {
	return ( do_get_mem_word( a ) << 16 ) | do_get_mem_word( ( ( ui3b* ) a ) + 2 );
}

LOCALINLINEFUNC ITCM_CODE ARM_CODE ui5b do_get_mem_long_aligned( ui3p a ) {
	return __builtin_bswap32( *( ( ui5b* ) a ) );
}

LOCALINLINEFUNC ITCM_CODE ARM_CODE void do_put_mem_long_aligned( ui3p a, ui5b v ) {
	*( ( ui5b* ) a ) = __builtin_bswap32( v );
}

#if 0
#if BigEndianUnaligned
#define do_get_mem_long(a) ((ui5r)*((ui5b *)(a)))
#elif HaveMySwapUi5r && LittleEndianUnaligned
#define do_get_mem_long(a) (MySwapUi5r((ui5r)*((ui5b *)(a))))
#else
LOCALINLINEFUNC ui5r do_get_mem_long(ui3p a)
{
#if LittleEndianUnaligned
#if 0
	ui5b b = (*((ui5b *)(a)));
	return ((b & 0x000000FF) << 24)
		|  ((b & 0x0000FF00) <<  8)
		|  ((b & 0x00FF0000) >>  8)
		|  ((b & 0xFF000000) >> 24);
#endif
#if 0
	ui5b b = (*((ui5b *)(a)));
	return ((b << 24) & 0xFF000000)
		|  ((b <<  8) & 0x00FF0000)
		|  ((b >>  8) & 0x0000FF00)
		|  ((b >> 24) & 0x000000FF);
	/*
		no, this doesn't do well with apple tools,
		instead try combining two 16 bit swaps.
	*/
#endif
	ui5b b = (*((ui5b *)(a)));
	ui4b b1 = b;
	ui4b b2 = b >> 16;
	ui4b c1 = ((b1 & 0x00FF) << 8) | ((b1 >> 8) & 0x00FF);
	ui4b c2 = ((b2 & 0x00FF) << 8) | ((b2 >> 8) & 0x00FF);

	return (((ui5r)c1) << 16) | ((ui5r)c2);
	/*
		better, though still doesn't use BSWAP
		instruction with apple tools for intel.
	*/
#else
	return (((ui5r)*a) << 24) | (((ui5r)*(a + 1)) << 16)
		| (((ui5r)*(a + 2)) << 8) | ((ui5r)*(a + 3));
#endif
}
#endif
#endif

#if UseEXTRAM
	LOCALINLINEPROC do_put_mem_byte( ui3p a, ui3b v ) {
		ui4b word = 0;
		int lo = 0;
		int hi = 0;
		int odd = 0;

		// True if address is not aligned
		odd = ( ( ui5b ) a ) & 1;

		// Align to halfword boundary
		a = ( ui3p ) ( ( ( ui5b ) a ) & ~1 );

		// Get current contents of halfword
		word = *( ( ui4p ) a );

		if ( ! odd ) {
			// Address was even; new data goes in the lo byte
			hi = word >> 8;
			lo = v;
		} else {
			// Address was odd; new data goes in the hi byte
			hi = v;
			lo = word & 0xFF;
		}

		// Place modified halfword back into memory
		*( ( ui4p ) a ) = ( hi << 8 ) | lo;
	}
#else
#define do_put_mem_byte(a, v) ((*((ui3b *)(a))) = (v))
#endif

#define do_put_mem_word( a, v ) ( *( ui4r* ) ( a ) ) = __builtin_bswap16( v )
#define do_put_mem_long( a, v ) ( *( ui5r* ) ( a ) ) = __builtin_bswap32( v )
