#pragma once
void mobileInit();
void mobileVertexBuffer(GLuint id);
void mobileActiveTexture(GLenum unit);
void mobileClientTexture(GLenum unit);
void mobileEnable(GLenum cap);
void mobileDisable(GLenum cap);
void mobileGetFloat(GLenum name, GLfloat *value);
void mobileDrawArrays(GLenum mode, GLint first, GLsizei count);
void mobileDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices);
void mobileReadPixels(int x, int y, int w, int h, GLenum format, GLenum type, void *dst);
struct MobileMesh { GLuint positions=0, uv=0, indices=0; void clear(); };
void mobileSubmit(MobileMesh &mesh, const void *verts, int count, int frames, const void *uv, int stride, const ushort *idx, int n, GLenum mode, GLuint tex, int a, int b, float t, int c, int d, float s, float blend);
extern bool mobileBatching;
bool mobileVisible(const vec &,const vec &);
void mobileFlush();
#ifndef MOBILEGL_IMPLEMENTATION
#define glEnable mobileEnable
#define glDisable mobileDisable
#define glGetFloatv mobileGetFloat
#define glDrawArrays mobileDrawArrays
#define glDrawElements mobileDrawElements
#define glReadPixels mobileReadPixels
#endif
