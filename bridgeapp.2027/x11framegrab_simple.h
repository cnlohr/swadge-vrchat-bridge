#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <X11/Xlib.h>
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <unistd.h>


XImage * lastImage = 0;
Display *display = 0;
Screen * screen = 0;
Window rootWindow = 0;
XWindowAttributes xwa;

uint32_t * X11buffer;
int X11overridecap;
int X11capwidth;
int X11capheight;

static int handler(Display * d, XErrorEvent *e	)
{
	fprintf( stderr, "FAIL: %p\n", d ) ;
}


static int CapScreen()
{
	int lx, ly;
	static int did_set_handler;

	if( !did_set_handler )
	{
		XSetErrorHandler( handler );
	}

	if( !display )
	{
		display = XOpenDisplay( 0 );
	   	screen = XDefaultScreenOfDisplay(display);
		rootWindow = DefaultRootWindow(display);
		XGetWindowAttributes(display, rootWindow, &xwa);
	}

	if( !X11overridecap )
	{
		X11capwidth = xwa.width;
		X11capheight = xwa.height;
	}

	if( lastImage )
		XDestroyImage( lastImage );

	lastImage = XGetImage( display, rootWindow, 0, 0, X11capwidth, X11capheight, AllPlanes, XYPixmap);

	if( lastImage->bitmap_pad != 32 )
	{
		fprintf( stderr, "Bad bitmap pad\n" );
		return -1;
	}

	uint32_t * bp = X11buffer = (uint32_t*)malloc( X11capwidth * X11capheight * 4 );

	// DUMB: Windows 3.1 Print Window function flips upside down, we dumbly mimic it.
	int yoffset = xwa.height - X11capheight;
	for( ly = X11capheight-1; ly >= 0; ly-- )
	{
		for( lx = 0; lx < X11capwidth; lx++ )
		{
			uint32_t px = XGetPixel( lastImage, lx, ly );
			(*bp++) = ((px&0xff)) | ((px&0xff00)) | ((px&0xff0000)) | 0xff000000;
			//(*bp++) = ((px&0xff)<<16) | ((px&0xff00)) | ((px&0xff0000)>>16) | 0xff000000;
			//(*bp++) = ((px&0xff)<<8) | ((px&0xff00)<<8) | ((px&0xff0000)<<8) | 0xff;;
		}
	}

	return 0;
}

