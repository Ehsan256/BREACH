#include "gl_loader.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <cstdlib>

PFNGLGENVERTEXARRAYSPROC glGenVertexArrays = nullptr;
PFNGLBINDVERTEXARRAYPROC glBindVertexArray = nullptr;
PFNGLDELETEVERTEXARRAYSPROC glDeleteVertexArrays = nullptr;
PFNGLGENBUFFERSPROC glGenBuffers = nullptr;
PFNGLBINDBUFFERPROC glBindBuffer = nullptr;
PFNGLBUFFERDATAPROC glBufferData = nullptr;
PFNGLBUFFERSUBDATAPROC glBufferSubData = nullptr;
PFNGLDELETEBUFFERSPROC glDeleteBuffers = nullptr;
PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray = nullptr;
PFNGLDISABLEVERTEXATTRIBARRAYPROC glDisableVertexAttribArray = nullptr;
PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer = nullptr;
PFNGLCREATESHADERPROC glCreateShader = nullptr;
PFNGLSHADERSOURCEPROC glShaderSource = nullptr;
PFNGLCOMPILESHADERPROC glCompileShader = nullptr;
PFNGLGETSHADERIVPROC glGetShaderiv = nullptr;
PFNGLGETSHADERINFOLOGPROC glGetShaderInfoLog = nullptr;
PFNGLATTACHSHADERPROC glAttachShader = nullptr;
PFNGLDELETESHADERPROC glDeleteShader = nullptr;
PFNGLCREATEPROGRAMPROC glCreateProgram = nullptr;
PFNGLLINKPROGRAMPROC glLinkProgram = nullptr;
PFNGLGETPROGRAMIVPROC glGetProgramiv = nullptr;
PFNGLGETPROGRAMINFOLOGPROC glGetProgramInfoLog = nullptr;
PFNGLUSEPROGRAMPROC glUseProgram = nullptr;
PFNGLDELETEPROGRAMPROC glDeleteProgram = nullptr;
PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation = nullptr;
PFNGLUNIFORM1IPROC glUniform1i = nullptr;
PFNGLUNIFORM1FPROC glUniform1f = nullptr;
PFNGLUNIFORM2FPROC glUniform2f = nullptr;
PFNGLUNIFORM3FPROC glUniform3f = nullptr;
PFNGLUNIFORM4FPROC glUniform4f = nullptr;
PFNGLUNIFORM3FVPROC glUniform3fv = nullptr;
PFNGLUNIFORM4FVPROC glUniform4fv = nullptr;
PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv = nullptr;

namespace {
// OpenGL defines location -1 as an ignored uniform write. Avoid sending these
// optimized-out fields through the driver on every material/actor draw.
PFNGLUNIFORM1IPROC rawUniform1i=nullptr;
PFNGLUNIFORM1FPROC rawUniform1f=nullptr;
PFNGLUNIFORM2FPROC rawUniform2f=nullptr;
PFNGLUNIFORM3FPROC rawUniform3f=nullptr;
PFNGLUNIFORM4FPROC rawUniform4f=nullptr;
PFNGLUNIFORM3FVPROC rawUniform3fv=nullptr;
PFNGLUNIFORM4FVPROC rawUniform4fv=nullptr;
PFNGLUNIFORMMATRIX4FVPROC rawUniformMatrix4fv=nullptr;
void APIENTRY uniform1i(GLint l,GLint v){if(l!=-1)rawUniform1i(l,v);}
void APIENTRY uniform1f(GLint l,GLfloat v){if(l!=-1)rawUniform1f(l,v);}
void APIENTRY uniform2f(GLint l,GLfloat a,GLfloat b){if(l!=-1)rawUniform2f(l,a,b);}
void APIENTRY uniform3f(GLint l,GLfloat a,GLfloat b,GLfloat c){if(l!=-1)rawUniform3f(l,a,b,c);}
void APIENTRY uniform4f(GLint l,GLfloat a,GLfloat b,GLfloat c,GLfloat d){if(l!=-1)rawUniform4f(l,a,b,c,d);}
void APIENTRY uniform3fv(GLint l,GLsizei n,const GLfloat* v){if(l!=-1)rawUniform3fv(l,n,v);}
void APIENTRY uniform4fv(GLint l,GLsizei n,const GLfloat* v){if(l!=-1)rawUniform4fv(l,n,v);}
void APIENTRY uniformMatrix4fv(GLint l,GLsizei n,GLboolean t,const GLfloat* v){if(l!=-1)rawUniformMatrix4fv(l,n,t,v);}
}
PFNGLACTIVETEXTUREPROC glActiveTexture = nullptr;
PFNGLGENERATEMIPMAPPROC glGenerateMipmap = nullptr;
PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers = nullptr;
PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer = nullptr;
PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D = nullptr;
PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = nullptr;
PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers = nullptr;

// graphics overhaul (Phase 0): optional entry points; a null pointer means the feature is unavailable at runtime.
PFNGLDRAWARRAYSINSTANCEDPROC glDrawArraysInstanced = nullptr;
PFNGLDRAWELEMENTSINSTANCEDPROC glDrawElementsInstanced = nullptr;
PFNGLVERTEXATTRIBDIVISORPROC glVertexAttribDivisor = nullptr;
PFNGLGETUNIFORMBLOCKINDEXPROC glGetUniformBlockIndex = nullptr;
PFNGLGETACTIVEUNIFORMBLOCKIVPROC glGetActiveUniformBlockiv = nullptr;
PFNGLUNIFORMBLOCKBINDINGPROC glUniformBlockBinding = nullptr;
PFNGLBINDBUFFERBASEPROC glBindBufferBase = nullptr;
PFNGLBINDBUFFERRANGEPROC glBindBufferRange = nullptr;
PFNGLCOMPRESSEDTEXIMAGE2DPROC glCompressedTexImage2D = nullptr;
PFNGLCOMPRESSEDTEXIMAGE3DPROC glCompressedTexImage3D = nullptr;
PFNGLTEXIMAGE3DPROC glTexImage3D = nullptr;
PFNGLTEXSTORAGE2DPROC glTexStorage2D = nullptr;
PFNGLBLITFRAMEBUFFERPROC glBlitFramebuffer = nullptr;
PFNGLDRAWBUFFERSPROC glDrawBuffers = nullptr;
PFNGLFRAMEBUFFERTEXTUREPROC glFramebufferTexture = nullptr;
PFNGLFRAMEBUFFERTEXTURELAYERPROC glFramebufferTextureLayer = nullptr;
PFNGLGETSTRINGIPROC glGetStringi = nullptr;
PFNGLMAPBUFFERRANGEPROC glMapBufferRange = nullptr;

void* wglGetProc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if (p == nullptr || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1)
        p = (void*)GetProcAddress(GetModuleHandleA("opengl32.dll"), name);
    return p;
}

#define LOAD(name) do { name = (decltype(name))wglGetProc(#name); if (!name) { missing++; OutputDebugStringA("Missing GL function: " #name "\n"); } } while(0)
#define LOAD_OPTIONAL(name) do { name = (decltype(name))wglGetProc(#name); if (!name) OutputDebugStringA("Optional GL function missing: " #name "\n"); } while(0)

bool glLoadFunctions() {
    int missing = 0;
    LOAD(glGenVertexArrays); LOAD(glBindVertexArray); LOAD(glDeleteVertexArrays);
    LOAD(glGenBuffers); LOAD(glBindBuffer); LOAD(glBufferData); LOAD(glBufferSubData); LOAD(glDeleteBuffers);
    LOAD(glEnableVertexAttribArray); LOAD(glDisableVertexAttribArray); LOAD(glVertexAttribPointer);
    LOAD(glCreateShader); LOAD(glShaderSource); LOAD(glCompileShader); LOAD(glGetShaderiv);
    LOAD(glGetShaderInfoLog); LOAD(glAttachShader); LOAD(glDeleteShader);
    LOAD(glCreateProgram); LOAD(glLinkProgram); LOAD(glGetProgramiv); LOAD(glGetProgramInfoLog);
    LOAD(glUseProgram); LOAD(glDeleteProgram); LOAD(glGetUniformLocation);
    LOAD(glUniform1i); LOAD(glUniform1f); LOAD(glUniform2f); LOAD(glUniform3f); LOAD(glUniform4f);
    LOAD(glUniform3fv); LOAD(glUniform4fv); LOAD(glUniformMatrix4fv);
    LOAD(glActiveTexture); LOAD(glGenerateMipmap);
    LOAD(glGenFramebuffers); LOAD(glBindFramebuffer); LOAD(glFramebufferTexture2D);
    LOAD(glCheckFramebufferStatus); LOAD(glDeleteFramebuffers);
    // graphics overhaul (Phase 0): all core GL 3.1/3.3 on a conforming driver; loaded so gaps are visible in the [gfx] report
    LOAD_OPTIONAL(glDrawArraysInstanced); LOAD_OPTIONAL(glDrawElementsInstanced); LOAD_OPTIONAL(glVertexAttribDivisor);
    LOAD_OPTIONAL(glGetUniformBlockIndex); LOAD_OPTIONAL(glUniformBlockBinding);
    LOAD_OPTIONAL(glGetActiveUniformBlockiv);
    LOAD_OPTIONAL(glBindBufferBase); LOAD_OPTIONAL(glBindBufferRange);
    LOAD_OPTIONAL(glCompressedTexImage2D); LOAD_OPTIONAL(glTexStorage2D);
    LOAD_OPTIONAL(glCompressedTexImage3D); LOAD_OPTIONAL(glTexImage3D);
    LOAD_OPTIONAL(glBlitFramebuffer); LOAD_OPTIONAL(glDrawBuffers);
    LOAD_OPTIONAL(glFramebufferTexture); LOAD_OPTIONAL(glFramebufferTextureLayer);
    LOAD_OPTIONAL(glGetStringi); LOAD_OPTIONAL(glMapBufferRange);
    if(!missing&&getenv("MW4_UNIFORMGUARD")&&!getenv("MW4_NOUNIFORMGUARD")) {
        rawUniform1i=glUniform1i;glUniform1i=uniform1i;rawUniform1f=glUniform1f;glUniform1f=uniform1f;
        rawUniform2f=glUniform2f;glUniform2f=uniform2f;rawUniform3f=glUniform3f;glUniform3f=uniform3f;
        rawUniform4f=glUniform4f;glUniform4f=uniform4f;rawUniform3fv=glUniform3fv;glUniform3fv=uniform3fv;
        rawUniform4fv=glUniform4fv;glUniform4fv=uniform4fv;rawUniformMatrix4fv=glUniformMatrix4fv;glUniformMatrix4fv=uniformMatrix4fv;
    }
    return missing == 0;
}

void logLine(const char* fmt, ...);

// Byte counters for the [gfx]/[load] reports: defined in render.cpp (incremented by Mesh::upload / createTexture*).
extern long long gfxTextureBytes;
extern long long gfxMeshBytes;

void glLogEnvironment() {
    const GLubyte* ver = glGetString(GL_VERSION);
    const GLubyte* renderer = glGetString(GL_RENDERER);
    const GLubyte* vendor = glGetString(GL_VENDOR);
    const GLubyte* glsl = glGetString(GL_SHADING_LANGUAGE_VERSION);
    logLine("[gfx] version=%s renderer=%s vendor=%s glsl=%s", ver ? (const char*)ver : "?", renderer ? (const char*)renderer : "?",
            vendor ? (const char*)vendor : "?", glsl ? (const char*)glsl : "?");
    GLint numExt = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExt);
    std::string all;
    bool s3tc = false, rgtc = false, bptc = false, aniso = false, texStorage = false, timerQuery = false, memNvx = false, memAti = false;
    for (GLint i = 0; i < numExt; i++) {
        const GLubyte* ext = glGetStringi ? glGetStringi(GL_EXTENSIONS, (GLuint)i) : nullptr;
        if (!ext) continue;
        const char* e = (const char*)ext;
        if (std::strstr(e, "texture_compression_s3tc")) s3tc = true;
        if (std::strstr(e, "texture_compression_rgtc")) rgtc = true;
        if (std::strstr(e, "texture_compression_bptc")) bptc = true;
        if (std::strstr(e, "texture_filter_anisotropic")) aniso = true;
        if (std::strstr(e, "ARB_texture_storage")) texStorage = true;
        if (std::strstr(e, "timer_query")) timerQuery = true;
        if (std::strstr(e, "gpu_memory_info")) memNvx = true;
        if (std::strcmp(e, "GL_ATI_meminfo") == 0) memAti = true;
        all += e; all += ' ';
    }
    logLine("[gfx] extensions %d: s3tc=%d rgtc=%d bptc=%d aniso=%d texstorage=%d timerquery=%d meminfo_nvx=%d", numExt,
            s3tc ? 1 : 0, rgtc ? 1 : 0, bptc ? 1 : 0, aniso ? 1 : 0, texStorage ? 1 : 0, timerQuery ? 1 : 0, memNvx ? 1 : 0);
    logLine("[gfx] entry points: instancing=%d ubo=%d compressed=%d texstorage=%d blit=%d drawbuffers=%d fbtex=%d stringi=%d maprange=%d",
            (glDrawArraysInstanced && glDrawElementsInstanced && glVertexAttribDivisor) ? 1 : 0,
            (glGetUniformBlockIndex && glGetActiveUniformBlockiv && glUniformBlockBinding && glBindBufferBase && glBindBufferRange) ? 1 : 0, glCompressedTexImage2D ? 1 : 0,
            (texStorage && glTexStorage2D) ? 1 : 0, glBlitFramebuffer ? 1 : 0, glDrawBuffers ? 1 : 0,
            (glFramebufferTexture && glFramebufferTextureLayer) ? 1 : 0, glGetStringi ? 1 : 0, glMapBufferRange ? 1 : 0);
    logLine("[gfx] material arrays: image3d=%d compressed3d=%d",glTexImage3D?1:0,glCompressedTexImage3D?1:0);
    if (memNvx) {
        GLint totalKb = 0, freeKb = 0;
        glGetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &totalKb);
        glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &freeKb);
        if (totalKb > 0) logLine("[gfx] vram dedicated %d MiB, available %d MiB", totalKb / 1024, freeKb / 1024);
    } else if (memAti) {
        GLint atiKb[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, atiKb);
        if (atiKb[0] > 0) logLine("[gfx] vram free (ATI) %d MiB", atiKb[0] / 1024);
    } else {
        logLine("[gfx] vram unavailable (no NVX/ATI memory extension); upload counters are not resident VRAM");
    }
    if (!all.empty()) logLine("[gfx] extension list: %s", all.c_str());
}
