#pragma once

#if defined(WIN32)
	#if defined USE_BUNNY_API_SHARED
		#ifdef BUNNY_API_LIB
			#define BAX_API __declspec(dllexport)
		#else
			#define BAX_API __declspec(dllimport)
		#endif
	#else
		#define BAX_API
	#endif
#else
	#define BAX_API
#endif

