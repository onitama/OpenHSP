
//
//	HSP3 External program manager
//	onion software/onitama 2004/6
//
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>
#include <ctype.h>
#include <locale.h>
#include <wchar.h>
#include <string>

#ifndef HSPMAC
#define USE_FFILIB
#endif

#include "../hsp3config.h"
#include "../hsp3code.h"
#include "../hsp3debug.h"
#include "../supio.h"
#include "../strbuf.h"

#include "hsp3ext_linux.h"
#ifdef USE_FFILIB
#include "hsp3extlib_ffi.h"
#endif

static HSPCTX *hspctx = NULL;		// Current Context
static HSPEXINFO *exinfo = NULL;	// Info for Plugins
static int *type;
static int *val;
static int *exflg;
static int reffunc_intfunc_ivalue;
static int64_t reffunc_intfunc_lvalue;
static int reset_flag = 0;

#define GetPRM(id) (&hspctx->mem_finfo[id])
#define strp(dsptr) &hspctx->mem_mds[dsptr]

/*------------------------------------------------------------*/
/*
		System Information initialization
*/
/*------------------------------------------------------------*/

static void InitSystemInformation(void)
{
	//		コマンドライン & システムフォルダ関連
	char *cl;
	char a1,a2;

	if (reset_flag) return;

	std::string executable = hspctx->modfilename;
#ifdef HSPLINUX
	char path[4096];
	ssize_t length = readlink("/proc/self/exe", path, sizeof(path));
	if (length > 0 && static_cast<size_t>(length) < sizeof(path)) {
		executable.assign(path, length);
	} else if (!executable.empty() && executable[0] != '/' && getcwd(path, sizeof(path))) {
		executable = std::string(path) + "/" + executable;
	}
#endif
	size_t separator = executable.find_last_of("/\\");
	std::string directory = separator == std::string::npos ? "" : executable.substr(0, separator);
	if (separator == 0) directory = "/";
	sbStrCopy(&(hspctx->modfilename), directory.c_str());
	if (directory.empty() || directory.back() != '/') directory += "/";
	directory += "hsptv/";
	sbStrCopy(&(hspctx->tvfoldername), directory.c_str());
	// HOME may be unset (env -i, system services); fall back to passwd.
	const char *home = getenv("HOME");
	if (home == NULL || *home == 0) {
		struct passwd *user = getpwuid(getuid());
		home = (user && user->pw_dir) ? user->pw_dir : "";
	}
	sbStrCopy(&(hspctx->homefoldername), (char *)home );

	//		Locale set
	setlocale(LC_ALL,"");
	cl = setlocale(LC_ALL,NULL);
	a1 = (char)tolower(cl[0]);
	a2 = (char)tolower(cl[1]);
	hspctx->langcode[0] = a1;
	hspctx->langcode[1] = a2;
	if ((a1=='j')&&(a2=='a')) {
		hspctx->language = HSPCTX_LANGUAGE_JP;
	}

	reset_flag = 1;
}



/*------------------------------------------------------------*/
/*
		type function
*/
/*------------------------------------------------------------*/

#ifdef USE_FFILIB
static int cmdfunc_ctrlcmd( int cmd )
{
	//		cmdfunc : TYPE_DLLCTRL
	//		(拡張DLLコントロールコマンド)
	//
	code_next();							// 次のコードを取得(最初に必ず必要です)

	switch( cmd ) {							// サブコマンドごとの分岐
	default:
		throw ( HSPERR_SYNTAX );
	}
	return RUNMODE_RUN;
}


static void *reffunc_ctrlfunc( int *type_res, int arg )
{
	//		reffunc : TYPE_DLLCTRL
	//		(拡張DLLコントロール関数)
	//
	void *ptr;
	int p1, p2;
	int64_t lp1, lp2;

	//			'('で始まるかを調べる
	//
	if ( *type != TYPE_MARK ) throw ( HSPERR_INVALID_FUNCPARAM );
	if ( *val != '(' ) throw ( HSPERR_INVALID_FUNCPARAM );
	code_next();

	ptr = &reffunc_intfunc_ivalue;
	*type_res = HSPVAR_FLAG_INT;

	switch( arg ) {							// サブコマンドごとの分岐
	case 0x100:								// callfunc
		{
		PVal *pval;
		PDAT *p;
		int fl;
		char *sptr;
		pval = code_getpval();
		p = HspVarCorePtrAPTR( pval, 0 );
		lp1 = code_getl();
		p2 = code_geti();
		fl = code_getdi(HSPVAR_FLAG_INT); // TODO MPTYPE_系を使うべきか？
		switch( fl ) {
		case HSPVAR_FLAG_NONE:
		case HSPVAR_FLAG_STR:
		case HSPVAR_FLAG_DOUBLE:
		case HSPVAR_FLAG_INT:
		case HSPVAR_FLAG_INT64:
			break;
		case HSPVAR_FLAG_LABEL:
		case HSPVAR_FLAG_STRUCT:
		case HSPVAR_FLAG_COMSTRUCT:
		case 7: // VARIANT
		case HSPVAR_FLAG_USERDEF:
		default:
			throw ( HSPERR_TYPE_MISMATCH );
		}
		reffunc_intfunc_lvalue = call_extfunc( (void *)lp1, (int**)p, p2, fl );
		switch( fl ) {
		case HSPVAR_FLAG_STR:
			ptr = sptr = code_stmp( strlen((char*)reffunc_intfunc_lvalue) + 1 );
			strcpy( sptr, (char*) reffunc_intfunc_lvalue );
			*type_res = HSPVAR_FLAG_STR;
			break;
		case HSPVAR_FLAG_INT:
			reffunc_intfunc_ivalue = (int)reffunc_intfunc_lvalue;
			ptr = &reffunc_intfunc_ivalue;
			*type_res = fl;
			break;
		case HSPVAR_FLAG_INT64:
			ptr = &reffunc_intfunc_lvalue;
			*type_res = fl;
			break;
		default:
			// TODO INT以外の対応
			break;
		}
		break;
		}

	case 0x103:								// 	libptr
		{
		//LIBDAT *lib;
		STRUCTDAT *st;
		switch( *type ) {
		case TYPE_DLLFUNC:
		case TYPE_MODCMD:
			p1 = *val;
			break;
		case TYPE_DLLCTRL:
			p1 = *val;
			if ( p1 >= TYPE_OFFSET_COMOBJ ) {
				p1 -= TYPE_OFFSET_COMOBJ;
				break;
			}
		default:
			throw ( HSPERR_TYPE_MISMATCH );
		}
		code_next();
		st = GetPRM( p1 );
		//lib = &hspctx->mem_linfo[ st->index ];
#ifdef HSP64
		reffunc_intfunc_lvalue = (uint64_t)st;
		ptr = &reffunc_intfunc_lvalue;
		*type_res = HSPVAR_FLAG_INT64;
#else
		reffunc_intfunc_ivalue = (int)st;
		ptr = &reffunc_intfunc_ivalue;
		*type_res = HSPVAR_FLAG_INT;
#endif
		break;
		}

	default:
		throw ( HSPERR_SYNTAX );
	}

	//			')'で終わるかを調べる
	//
	if ( *type != TYPE_MARK ) throw ( HSPERR_INVALID_FUNCPARAM );
	if ( *val != ')' ) throw ( HSPERR_INVALID_FUNCPARAM );
	code_next();

	return ptr;
}


static void *reffunc_dllcmd( int *type_res, int arg )
{
	//		reffunc : TYPE_DLLFUNC
	//		(拡張DLL関数)
	//

	//			'('で始まるかを調べる
	//
	if ( *type != TYPE_MARK ) throw ( HSPERR_INVALID_FUNCPARAM );
	if ( *val != '(' ) throw ( HSPERR_INVALID_FUNCPARAM );

	exec_dllcmd( arg, STRUCTDAT_OT_FUNCTION );
#ifdef HSP64
	*type_res = HSPVAR_FLAG_INT64;
	reffunc_intfunc_lvalue = hspctx->stat;
#else
	*type_res = HSPVAR_FLAG_INT;
	reffunc_intfunc_ivalue = hspctx->stat;
#endif

	//			')'で終わるかを調べる
	//
	if ( *type != TYPE_MARK ) throw ( HSPERR_INVALID_FUNCPARAM );
	if ( *val != ')' ) throw ( HSPERR_INVALID_FUNCPARAM );
	code_next();

#ifdef HSP64
	return &reffunc_intfunc_lvalue;
#else
	return &reffunc_intfunc_ivalue;
#endif
}
#endif

static int termfunc_dllcmd( int option )
{
	//		termfunc : TYPE_DLLCMD
	//
	return 0;
}

void hsp3ext_initsys( HSP3TYPEINFO *info )
{
	//		システム情報の初期化のみ行う (hgio_init より前に呼ぶ必要がある)
	hspctx = info->hspctx;
	exinfo = info->hspexinfo;
	type = exinfo->nptype;
	val = exinfo->npval;
	exflg = exinfo->npexflg;
	InitSystemInformation();
}

void hsp3typeinit_dllcmd( HSP3TYPEINFO *info )
{
	hspctx = info->hspctx;
	exinfo = info->hspexinfo;
	type = exinfo->nptype;
	val = exinfo->npval;
	exflg = exinfo->npexflg;

#ifdef USE_FFILIB
	info->cmdfunc = cmdfunc_dllcmd;
	info->reffunc = reffunc_dllcmd;
#endif
    info->termfunc = termfunc_dllcmd;

	InitSystemInformation();
#ifdef USE_FFILIB
	Hsp3ExtLibInit( info );
#endif
}

void hsp3typeinit_dllctrl( HSP3TYPEINFO *info )
{
	info->cmdfunc = cmdfunc_ctrlcmd;
	info->reffunc = reffunc_ctrlfunc;
}


/*------------------------------------------------------------*/
/*
		Sysinfo, getdir service
*/
/*------------------------------------------------------------*/

char *hsp3ext_sysinfo(int p2, int* res, char* outbuf)
{
	//		System strings get
	//
	int fl;
	char *p1;
	fl = HSPVAR_FLAG_INT;
	p1 = outbuf;
	*p1=0;

	switch(p2) {
	case 0:
#ifdef HSPLINUX
        strcpy( p1, "Linux" );
#endif
#ifdef HSPMAC
        strcpy( p1, "MacOS" );
#endif
		fl=HSPVAR_FLAG_STR;
		break;
	case 1:
		break;
	case 2:
		break;
	case 3:
		*(int*)p1 = hspctx->language;
		break;
	default:
		return NULL;
	}
	*res = fl;
	return p1;
}


char* hsp3ext_getdir(int id)
{
	//		dirinfo命令の内容を設定する
	//
	if ( hspctx==NULL ) return "";
	char *p = hspctx->stmp;
	*p = 0;
	int cutlast = 0;

	switch( id ) {
	case 0:				//    カレント(現在の)ディレクトリ
#if defined(HSPLINUX)||defined(HSPEMSCRIPTEN)||defined(HSPMAC)
		getcwd( p, HSP_MAX_PATH );
		cutlast = 1;
#endif
		break;
	case 1:				//    HSPの実行ファイルがあるディレクトリ
		p = hspctx->modfilename;
		break;
	case 2:				//    Windowsディレクトリ
		break;
	case 3:				//    Windowsのシステムディレクトリ
		break;
	case 4:				//    コマンドライン文字列
		p = hspctx->cmdline;
		break;
	case 5:				//    HSPTV素材があるディレクトリ
#if defined(HSPDEBUG)||defined(HSP3IMP)
		p = hspctx->tvfoldername;
#else
		p = "";
#endif
		break;
	case 6:				//    ランゲージコード
		p = hspctx->langcode;
		break;
	case 0x10005:			//    マイドキュメント
		p = hspctx->homefoldername;
		break;
	default:
		throw HSPERR_ILLEGAL_FUNCTION;
	}

	//		最後の'/'を取り除く
	//
	if (cutlast) {
		CutLastChr(p, '/');
	}
	return p;
}


void hsp3ext_execfile(char* msg, char* option, int mode)
{
#if defined(HSPLINUX)||defined(HSPMAC)
	system(msg);
#endif
}



