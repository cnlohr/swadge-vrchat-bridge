#include <stdio.h>

#include "os_generic.h"
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#ifdef LINUX
#define Sleep(x) usleep((x)*1000)
#define DISABLERTMP
#else
#include <windows.h>
#include <winapi/psapi.h>
#endif

#define CNFG_IMPLEMENTATION
#define CNFGOGL
#define sqrtf sqrt
#include "rawdraw_sf.h"

#define SWADGEDMX_IMPLEMENTATION
#include "swadgedmx.h"

#ifdef LINUX
	#define CAPWIDTH 384
	#define DATAHEIGHT 300
#else
	#define CAPWIDTH 64
	#define DATAHEIGHT 300
#endif


#include "minichlink.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

int akey;

og_mutex_t HidMutex;

#ifdef LINUX
// X11 screengrab.
#include "x11framegrab_simple.h"
#else
HWND wnd = 0;
HDC screen;
HDC target;
HBITMAP bmp;
BOOL CALLBACK EnumWindowsProc( HWND hwnd, LONG lParam );
#endif

uint32_t * bmpBuffer;
uint32_t width;
uint32_t height;
int offset_x, offset_y;
float fSendTimeMS;

void HandleKey( int keycode, int bDown ){ if( keycode == ' ' && bDown ) akey = !akey; }
void HandleButton( int x, int y, int button, int bDown ) { }
void HandleMotion( int x, int y, int mask ) { }
void HandleDestroy() { }
const char * mycasestr( const char * haystack, const char * needle );
int is_real_vrchat_window;


#define MAX_BIG_LANTERNS 8
uint32_t BigLanternColors[MAX_BIG_LANTERNS];

void * BigLanternsThread( void * )
{
	void * BigLanternMinichlinks[MAX_BIG_LANTERNS] = { 0 };
	double TimeLeftForLanternConnect[MAX_BIG_LANTERNS] = { 0 };
	struct MiniChlinkFunctions * mcfo[MAX_BIG_LANTERNS] = { 0 };

	double dNow, dLast;
	dLast = dNow = OGGetAbsoluteTime();
	int phase = 0;
	while(1)
	{
		dNow = OGGetAbsoluteTime();
		double dT = dNow - dLast;
		dLast = dNow;

		phase++;
		if( phase >= 5 ) phase = 0;

		int useLanterns = 1;
		int i;
		for( i = 0; i < useLanterns; i++ )
		{
			void * dev = BigLanternMinichlinks[i];
			struct MiniChlinkFunctions * mcf = mcfo[i];
			if( dev != 0 )
			{
				if( phase < 4 )
				{
					uint32_t color = BigLanternColors[i];

					float r = ((color>>16)&0xff)/255.0;
					float g = ((color>>8 )&0xff)/255.0;
					float b = ((color>>0 )&0xff)/255.0;

					float minv = 1;
					float maxv = 0;
					if( r < minv ) minv = r;
					if( g < minv ) minv = g;
					if( b < minv ) minv = b;
					if( r > maxv ) maxv = r;
					if( g > maxv ) maxv = g;
					if( b > maxv ) maxv = b;

					r -= minv;
					g -= minv;
					b -= minv;
					float sat = maxv - minv;
					// maxv = val
					r *= 1.0 / (sat+.001);
					g *= 1.0 / (sat+.001);
					b *= 1.0 / (sat+.001);

					// compute hue (but hue = 0 = pure red)
					float hue = 0;
					float center = 0.0;
					if( r >= g && r >= b )
					{
						hue = 0.0;
						if( g > b )
							hue += (g / r) / 6.0;
						else
							hue -= (b / r) / 6.0;
					}
					else if( g >= r && g >= b )
					{
						hue = 1.0/3.0;
						if( b > r )
							hue += (b / g) / 6.0;
						else
							hue -= (r / g) / 6.0;
					}
					else
					{
						//if( b > r && b > b )
						hue = 2.0/3.0;
						if( g > r )
							hue -= (g / b) / 6.0;
						else
							hue += (r / b) / 6.0;
					}
					if( hue < 0 ) hue += 1;

					hue += 1.0/6.0; // Because otherwise 0 would be purple.
	//printf( "%f %f %f  %f\n", r,g,b, hue );

					// Map to 1..9 (Cut out 0, 10, 11) for chroma
					uint8_t channels[12] = { 0 };
					for( int i = 0; i < 12; i++ )
					{
						if( i == 0 || i > 9 ) continue;
						float huecenter = ( i - 1 ) / 9.0; //-1 because 0 doesn't exist.
						float huedist = huecenter - hue;
						if( huedist < 0 ) huedist = -huedist;
						if( huedist > 0.5 ) huedist = 1-huedist;
						if( huedist < 0 ) huedist = -huedist;
						float power = 1.0-huedist * 7.0; // TODO: Saturation here.
						int outv = pow( power, 0.8 ) * maxv * 256;
						if( outv < 0 ) outv = 0;
						if( outv > 255 ) outv = 255;
						channels[i] = outv;
					}

					int ret;
					
					char buffer[512];
					ret = mcf->PollTerminal( dev, buffer, sizeof(buffer)-1,
						0x00a | (channels[0+phase*3]<<16) | ((0x30+phase*3) << 8) | ((0x31+phase*3) << 24),
						0x00 | (channels[1+phase*3]<<0) | ((0x32+phase*3) << 8) | (channels[2+phase*3] << 16 ) );

					if( ret < 0 )
					{
						mcf->Exit( dev );
						BigLanternMinichlinks[i] = 0;
						mcfo[i] = 0;
						dev = 0;
					}
				}
				else if( phase == 4 )
				{
					// Check on iSLER
					uint8_t buffer[256];

					int sendLen = 22;

					buffer[0] = 'i'; // for iSLER
					buffer[1] = 2; // for PHY_1M
					buffer[2] = 7;
					buffer[3] = sendLen; // TX Len
					buffer[4] = 0x5a; // 0xa5c73a5a
					buffer[5] = 0x3a; // 0xa5c73a5a
					buffer[6] = 0xc7; // 0xa5c73a5a
					buffer[7] = 0xa5; // 0xa5c73a5a
					buffer[8] = 0x02; // ???
					buffer[9] = 0x16; // ???

					buffer[10] = 0xaa; // MAC
					buffer[11] = 0xbb; // MAC
					buffer[12] = 0xcc; // MAC
					buffer[13] = 0xdd; // MAC
					buffer[14] = 0xee; // MAC
					buffer[15] = 0xff; // MAC

					buffer[16] = 0x0d; // CMD (0x0d = 

					buffer[17] = 0x00;
					buffer[18] = 0x00;
					buffer[19] = 0x00; // [unused
					buffer[20] = 0xff; // B
					buffer[21] = 0xff; // R
					buffer[22] = 0xff; // G

					uint8_t * bret = buffer;
					int ret = mcf->BinaryVendorCommand( dev, buffer, sendLen+8, &bret, sizeof(buffer) );
					int rxlen = bret - buffer;
					//printf( "RET: %d %d\n", ret, rxlen );
					int i;
					for( i = 0; i < ret; i++ )
					{
						printf( "%02x ", buffer[i] );
					}
					printf( "\n" );
				}
			}

			if( dev == 0 )
			{
				TimeLeftForLanternConnect[i] -= dT;
				if( TimeLeftForLanternConnect[i] < 0 )
				{
					init_hints_t hints = { 0 };
					hints.programmer_serial_number = "fun570_3780e8647f9c"; // Todo fixup serial.
					dev = BigLanternMinichlinks[i] = MiniCHLinkInitAsDLL( &mcfo[i], &hints);
					printf( "Found programmer %p\n", BigLanternMinichlinks[i]);
				}
			}
		}
		if( phase == 3 ) usleep(5000);
	}
}


void ComputeRGBs( int ox, int oy, int classic, int twopole, int doaorus )
{
	uint8_t dmx512[512];
	int l;
#if 0
	// Really basic colorchord.
	int max_lin_leds = 128;
	int l;
	for( l = 0; l < 128; l++ )
	{
		int lx = (l%2)+2;
		int ly = l/2 + 184;
		uint32_t bb = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
		dmx512[l*3+0] = bb >> 16;
		dmx512[l*3+1] = bb >> 8;
		dmx512[l*3+2] = bb >> 0;
	}
	for( ; l < sizeof( dmx512 ) / 3; l++ )
	{
		int tid = l - 128;
		int lx = (tid%2)+0;
		int ly = tid/2 + 184;
		uint32_t bb = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
		dmx512[l*3+0] = bb >> 16;
		dmx512[l*3+1] = bb >> 8;
		dmx512[l*3+2] = bb >> 0;
	}
#endif
	//int classic = 0;  //If 0 uses autocorr
	//int twopole = 0;
	int nrl = twopole?24:84;
	for( l = 0; l < nrl; l++ )
	{
		int cccell = (l / (float)(nrl))*128;

		int lx = (cccell% 2) + 2;
		int ly = cccell/2 + 184;
		uint32_t bb = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
		int r = (bb>>16)&0xff;
		int g = (bb>>8)&0xff;
		int b = (bb>>0)&0xff;

		int tl = nrl - l; //asymmetric (84-83) = 1.
		
		
		float bbm  = 1.0;
		if( classic )
		{
			int ccsamp = twopole?(tl*2):tl;
			lx = (ccsamp % 2) + 4;
			ly = ccsamp/2 + 184;
			uint32_t b01 = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
			lx = (ccsamp % 2) + 6;
			ly = ccsamp/2 + 184;
			uint32_t b23 = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
			
			int b0 = (b01 >> 16)&0xff;
			int b1 = (b01 >> 8 )&0xff;
			int b2 = (b23 >> 16)&0xff;
			int b3 = (b23 >> 8 )&0xff;
			
			//printf( "%d %d %d %d %d\n", l, b0, b1, b2, b3 );
			
			bbm = ( b0 + b1 + b2 + b3 + 8 ) / 800.0;
		} else {
			int ccsamp = twopole?(tl*3):tl;

			lx = (ccsamp % 2) + 8;
			ly = ccsamp/2 + 184;
			uint32_t b01 = bmpBuffer[width*(DATAHEIGHT-ly+oy-1)+lx+ox];
			
			int b0 = (b01 >> 16)&0xff;
			int b1 = (b01 >> 8 )&0xff;
			//printf( "%d %d %d %d %d\n", l, b0, b1, b2, b3 );
			
			bbm = ( b0 + b1 + 8 ) / 500.0;							
		}

		r *= bbm;
		g *= bbm;
		b *= bbm;
		
		if( r < 0 ) r = 0; if( r > 255 ) r = 255;
		if( g < 0 ) g = 0; if( g > 255 ) g = 255;
		if( b < 0 ) b = 0; if( b > 255 ) b = 255;
		
		dmx512[l*3+0] = r;
		dmx512[l*3+1] = g;
		dmx512[l*3+2] = b;
		if( twopole )
		{
			dmx512[72+l*3+0] = r;
			dmx512[72+l*3+1] = g;
			dmx512[72+l*3+2] = b;
		}
		else if( doaorus )
		{
		}
		else
		{
			dmx512[501-l*3+0] = r;
			dmx512[501-l*3+1] = g;
			dmx512[501-l*3+2] = b;
		}
	}
	static int frame;
	frame++;
	//for( l = 0; l < 512; l++ ) dmx512[l] = frame;
	SwadgeUpdateDMX( dmx512, sizeof( dmx512 ) );
}


int main( int argc, char ** argv )
{
	char cts[256];
	
	int i;

	OGCreateThread( BigLanternsThread, 0 );

	CNFGSetup( argv[0], 480, 890);

	float dataf[DATAHEIGHT][3][3];
	uint32_t datai[DATAHEIGHT][3][3];
	uint32_t datapix[DATAHEIGHT][3*4];

	double LastGameTime = 0;
	double DeltaGameTime;

	double deltaTime;
	double dLast;
	while(1)
	{
		short w, h;
		double st = OGGetAbsoluteTime();
		deltaTime = st - dLast;
		dLast = st;

		CNFGClearFrame();
		CNFGHandleInput();
		CNFGGetDimensions( &w, &h );
		CNFGColor( 0xffffffff );

#ifdef LINUX
		X11overridecap = 1;
		X11capwidth = CAPWIDTH;
		X11capheight = DATAHEIGHT + 480;

		if( CapScreen() == 0 )
		{
			bmpBuffer = X11buffer;
			width = X11capwidth;
			height = X11capheight;

#else
		if( wnd )
		{
			// Normal code
			SelectObject(target, bmp);
			PrintWindow( wnd, target, 2 );

			BITMAPINFO bminfo;
			bminfo.bmiHeader.biBitCount = 32;
			bminfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			bminfo.bmiHeader.biCompression = BI_RGB;//BI_BITFIELDS;
			bminfo.bmiHeader.biPlanes = 1;
			bminfo.bmiHeader.biWidth = width;
			bminfo.bmiHeader.biHeight = height;
			bminfo.bmiHeader.biSizeImage = width * 4 * height; // must be DWORD aligned
			bminfo.bmiHeader.biXPelsPerMeter = 0;
			bminfo.bmiHeader.biYPelsPerMeter = 0;
			bminfo.bmiHeader.biClrUsed = 0;
			bminfo.bmiHeader.biClrImportant = 0;
			bmpBuffer = realloc(bmpBuffer, bminfo.bmiHeader.biSizeImage);
			int r = GetDIBits(target, bmp, 0, height, bmpBuffer, &bminfo, DIB_RGB_COLORS);

			// Debug: Just output
			if( 0 ) 
			{
				printf( "xWND: %d %d %d // %d\n", wnd, width, height, r );
				// Update for output.
				int i;
				for( i = 0; i < width*height; i++ )
				{
					uint32_t k = bmpBuffer[i];
					bmpBuffer[i] = ((k&0x0000ff)<<8) | ((k&0x00ff00)<<8) | ((k&0xff0000)<<8) | 0xff;
				}

				// Display what we say.
				CNFGUpdateScreenWithBitmap( bmpBuffer, width, height );
				CNFGSwapBuffers();
				Sleep(1);
				continue;
			}

			if( r != height )
			{
				printf( "R/H: %d %d\n", r, height );
				if( bmp ) DeleteObject( bmp );
				if( target ) ReleaseDC( wnd, target );
				wnd = 0;
				goto final;
			}

#endif
			int i;

			//stbi_write_png( "ttype.png", width, height, 4, bmpBuffer, width*4);

			
			int recheck = 0;
			int ox, oy;
			int x, y;
			for( y = 0; y < height-DATAHEIGHT+2; y++ )
			for( x = 0; x < width-8; x++ )
			{
				if( y == 0 )
				{
					ox = offset_x;
					oy = offset_y;
				}
				else
				{
					ox = x;
					oy = y-1;offset_x = ox;
					offset_y = oy;
				}
				
				uint32_t dataithis[1][3];
				memset( dataithis, 0, sizeof( dataithis ) );

				//for( i = 0; i < 1; i++ )
				i = DATAHEIGHT-1;
				{
					int j;
					for( j = 0; j < 4; j++ )
					{
						uint32_t col = bmpBuffer[width*(i+oy)+j+ox];
						//datapix[DATAHEIGHT-i-1][j] = col;
						uint32_t r = (col>>16)&0xff;
						uint32_t g = (col>>8)&0xff;
						uint32_t b = (col)&0xff;
						dataithis[DATAHEIGHT-i-1][0] |= r<<(j*8);
						dataithis[DATAHEIGHT-i-1][1] |= g<<(j*8);
						dataithis[DATAHEIGHT-i-1][2] |= b<<(j*8);
					}
				}
				// If we've been found (we usually hit this the first time through the loop.
				if( dataithis[0][0] == 0xaaaaaaaa && dataithis[0][1] == 0xa5a5a5a5 && dataithis[0][2] == 0x5a5a5a5a )
				{
					goto found;
				}
			}
			CNFGPenX = width+1; CNFGPenY = 0;
			CNFGDrawText( "Could not find data.", 2 );
			goto final;
		found:
			memset( datai, 0, sizeof( datai ) );

			for( i = 0; i < DATAHEIGHT; i++ )
			{
				int j;
				int xchunk;
				for( xchunk = 0; xchunk < 3; xchunk++ )
				{
					for( j = 0; j < 4; j++ )
					{
						uint32_t col = bmpBuffer[width*(i+oy)+j+ox+xchunk*4];
						datapix[DATAHEIGHT-i-1][j+xchunk*4] = col;
						uint32_t r = (col>>16)&0xff;
						uint32_t g = (col>>8)&0xff;
						uint32_t b = (col)&0xff;
						datai[DATAHEIGHT-i-1][xchunk][0] |= r<<(j*8);
						datai[DATAHEIGHT-i-1][xchunk][1] |= g<<(j*8);
						datai[DATAHEIGHT-i-1][xchunk][2] |= b<<(j*8);
					}
				}
			}

			memcpy( dataf, datai, sizeof( datai ) );
			CNFGColor( 0xffffffff );
			CNFGPenX = width+1; CNFGPenY = 0;
			sprintf( cts, "%08x %08x %08x %08x\n", datai[0][0][0], datai[0][0][1], datai[0][0][2], datai[0][0][3] );
			CNFGDrawText( cts, 2 );

			#define LIGHTS_OFFSET 184
			int l;
			for( l = 0; l < 24; l++ )
			{
				int y = LIGHTS_OFFSET + l;
				CNFGPenX = width+1; CNFGPenY = 300 + l * 10;
				uint32_t k = bmpBuffer[width*(DATAHEIGHT-y+oy-1)+x+ox];
				
				if( l < MAX_BIG_LANTERNS )
					BigLanternColors[l] = k;

				CNFGColor( (k<<8) | 0xff );
				CNFGTackRectangle( CNFGPenX, CNFGPenY, CNFGPenX+8, CNFGPenY+8 );
			}

			
			// Interface Object position.  This is the stuff in the first 6 rows the appdataexporter
			for( y = 2; y < 25; y++ )
			{
				CNFGColor( 0xffffffff );
				CNFGPenX = width+1; CNFGPenY = (y-1) * 12;
				sprintf( cts, "%2d %f %f %f\n", y, dataf[y][0][0], dataf[y][0][1], dataf[y][0][2] );
				CNFGDrawText( cts, 2 );
			}




			DeltaGameTime = dataf[4][0][1] - LastGameTime;
			LastGameTime = dataf[4][0][1];

			if( DeltaGameTime > 0 )
			{
				{
					ComputeRGBs( ox, oy, 0, 0, 0 );
				}

			}

			
			// Now, get to the heart of it.  The poses.
#if 0
			for( i = 1; i < 16; i++ )
			{
				int red = dataf[i][0]*255;
				int grn = dataf[i][1]*255;
				int blu = dataf[i][2]*255;
				if( red < 0 ) red = 0; if( red > 255 ) red = 255;
				if( grn < 0 ) grn = 0; if( grn > 255 ) grn = 255;
				if( blu < 0 ) blu = 0; if( blu > 255 ) blu = 255;
				uint32_t k = (((uint32_t)red)<<24) | (grn<<16) | (blu<<8) | 0xff;

				CNFGPenX = width+1; CNFGPenY = 20 + i*10;
				if( i == 5 )
				{
					// Gradient Ramp
					sprintf( cts, "%02x %02x %02x %02x %02x %02x %02x %02x\n",
						datapix[i][0] >>16&0xff, datapix[i][1] >>16&0xff, datapix[i][2] >>16&0xff, datapix[i][3] >>16&0xff,
						datapix[i][4] >>16&0xff, datapix[i][5] >>16&0xff, datapix[i][6] >>16&0xff, datapix[i][7] >>16&0xff
						);
				}
				else
				{
					sprintf( cts, "%f %f %f %f %08x\n", dataf[i][0], dataf[i][1], dataf[i][2], dataf[i][3], k );
				}
				CNFGColor( 0xffffffff );
				CNFGDrawText( cts, 2 );
				CNFGColor( k );
				CNFGTackRectangle( CNFGPenX+300, CNFGPenY, CNFGPenX+310, CNFGPenY+10 );
			}
			
			for( y = 0; y < 16; y++ )
			{
				for( x = 0; x < 8; x++ )
				{
					CNFGPenX = width+1 + x * 10; CNFGPenY = 300 + y * 10;
					uint32_t k = datapix[y+24][x];
					CNFGColor( (k<<8) | 0xff );
					CNFGTackRectangle( CNFGPenX, CNFGPenY, CNFGPenX+10, CNFGPenY+10 );
				}
			}

			uint32_t fk = htonl(datapix[24][0]<<8);
			minioscSend( osc, "/opc/zone6", ",r", fk );
			minioscSend( osc, "/opc/zoneall", ",r", fk );
#endif

		final:
						
			// Update for output.
			for( i = 0; i < width*height; i++ )
			{
				uint32_t k = bmpBuffer[i];
				bmpBuffer[i] = ((k&0x0000ff)<<8) | ((k&0x00ff00)<<8) | ((k&0xff0000)<<8) | 0xff;
			}

			// Display what we say.
			CNFGUpdateScreenWithBitmap( bmpBuffer, width, height );
		}
		else
		{
#ifdef LINUX
			fprintf( stderr, "Problem with screengrab\n" );
#else
			// Keep searching
			is_real_vrchat_window = 0;
printf( "_______________\n" );
			EnumWindows( (WNDENUMPROC)EnumWindowsProc, (LPARAM)0 );
printf( "+WND: %d\n", wnd );
			CNFGPenX = 65; CNFGPenY = 0;
			CNFGDrawText( "Searching for VRChat", 2 );

			if( wnd )
			{
				printf( "Found window %d\n", wnd );
				
				screen = GetDC(wnd);
				target = CreateCompatibleDC(screen);
				printf( "WND: %d\nDC: %08x\nTARGET: %08x\n", wnd, screen, target );
				width = CAPWIDTH;
				height = DATAHEIGHT + 280;
				bmp = CreateCompatibleBitmap(screen, width, height);
			}
#endif
		}
		
		// Returns 0 if failed to find, otherwise, returns a handle.

		CNFGColor( 0xff0000ff );
		CNFGPenX = width+1; CNFGPenY = height-10;
		CNFGDrawText( "TODO: Swadge Status.", 2 );

#if 0
		if( !swadge )
		{
		}
		else
		{
			CNFGPenX = width+1; CNFGPenY = height-10;
			CNFGColor( 0xffffffff );
			char st[1024];
			sprintf( st, "Swadge Connected.\nSend Time: %.3fms", fSendTimeMS );
			CNFGDrawText( st, 2 );
		}
#endif

		CNFGSwapBuffers();
		Sleep(1);
	}

	return 0;
}



#ifdef LINUX

#else
BOOL CALLBACK EnumWindowsProc( HWND hwnd, LONG lParam )
{
    CHAR windowname[1024] = { 0 };
    CHAR windowexe[1024] = { 0 };
	DWORD process = 0;
	DWORD r = GetWindowThreadProcessId( hwnd, &process );
	HANDLE Handle = OpenProcess(
                  PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
                  FALSE,
                  process
                );
	if (Handle)
	{
		GetModuleFileNameExA(Handle, 0, windowexe, sizeof(windowexe));
		CloseHandle(Handle);
	}
	RECT rect;
	GetWindowRect( hwnd, &rect );

	if( rect.right - rect.left == 0 && rect.bottom - rect.top == 0 )
	{
		return TRUE;
	}

	printf( "%s\n", windowexe );
    SendMessage( hwnd, WM_GETTEXT, sizeof(windowname), (LPARAM)(void*)windowname );
	

//	if( rect.right > 200 && rect.bottom > 200 )
//		printf( ":%s:%s: %d %d\n", windowname, windowname, rect.right, rect.bottom );

	if( mycasestr( windowexe, "VRChat" ) && rect.right > 10 && rect.bottom > 10 && 
		strcmp( windowname, "VRChat" ) == 0 )
	{
		printf( "%s / %s / %d %d\n", windowname, windowexe, rect.right, rect.bottom );
		printf( "********\n" );
		is_real_vrchat_window = 1;
		wnd = hwnd;
	}

//C:\Program Files\Unity\Hub\Editor\2022.3.6f1\Editor\Unity.exe / swadge-bridge-demo - VRCDefaultWorldScene - Windows, Mac, Linux - Unity 2022.3.6f1 <DX11> / 3227 / 1448 / 0 / 6279324 / 0
//printf( "%s / %s / %d / %d / %d / %d / %d\n", windowexe, windowname, rect.right, rect.bottom, is_real_vrchat_window,
//		mycasestr( windowexe, "editor\\unity" ), mycasestr( windowname, "Windows, Mac, Linux"  ) );

	if( mycasestr( windowexe, "editor\\unity" ) && rect.right > 10 && rect.bottom > 10 && 
		mycasestr( windowname, "Windows, Mac, Linux" ) && !is_real_vrchat_window )
	{
		printf( "%s / %s / %d %d\n", windowname, windowexe, rect.right, rect.bottom );
		printf( "********\n" );
		wnd = hwnd;
	}
    return TRUE;
}
#endif


const char * mycasestr( const char * haystack, const char * needle )
{
	int ch = 0;
	if( !haystack || !needle ) return 0;
	int hl = strlen( haystack );
	int nl = strlen( needle );
	for( ch = 0; ch < hl-nl; ch++ )
	{
		int m;
		for( m = 0; m < nl; m++ )
		{
			if( toupper( haystack[ch+m] ) != toupper( needle[m] ) )
			{
				break;
			}
		}
		if( m == nl )
		{
			return haystack + m;
		}
	}
	return 0;
}
