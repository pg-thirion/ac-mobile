#ifdef AC_GLES3
#define MOBILEGL_IMPLEMENTATION
#define GL_GLEXT_PROTOTYPES
#include <initializer_list>
#include "cube.h"
#include <android/log.h>

extern int minimaplastsize;
extern "C" {
void glBindBufferBase(GLenum,GLuint,GLuint);
void glClearDepthf(float);
void glDrawElementsInstanced(GLenum, GLsizei, GLenum, const void *, GLsizei);
void glGenFramebuffers(int, GLuint *);
void glBindFramebuffer(GLenum, GLuint);
void glFramebufferTexture2D(GLenum, GLenum, GLenum, GLuint, int);
void glDeleteFramebuffers(int,const GLuint *);
}

namespace
{
struct MatrixStack
{
    glmatrixf m[32];
    int depth;
    glmatrixf &top() { return m[depth]; }
    void apply(const float *v) { glmatrixf tmp; tmp.mul(top().v,v); top()=tmp; }
};
MatrixStack matrices[4];
int matrixMode=GL_MODELVIEW, unit=0, client=0;
MatrixStack &stack() { return matrices[matrixMode==GL_MODELVIEW ? 0 : matrixMode==GL_PROJECTION ? 1 : 2+unit]; }
struct Tint { float r,g,b,a; };
struct StreamVertex { float x,y,z,u,v; Tint color; };
Tint tint={1,1,1,1}, fogColor={}, constantColor={};
float uv[2], fogNear, fogFar=1, alphaRef;
bool texturing[2], fogEnabled, alpha, wire;
int combine[2], scale[2]={1,1}, firstSource[2];
struct Attribute
{
    int size; GLenum type; GLsizei stride; const void *data; GLuint buffer; bool enabled;
};
Attribute attrs[4];
vector<StreamVertex> immediate;
GLenum primitive;
GLuint vertexBuffer;
struct Pipeline
{
    GLuint program;
    GLint mv, proj, texmat, texmat1, fog, fogcolor, params, constant;
    glmatrixf lastMV,lastProj,lastTex[2];
    Tint lastFog,lastColor,lastParams,lastConstant;
    bool ready;
};
Pipeline simple, animated, textured, solid;
Pipeline &pipeline()
{
    if(alpha || texturing[1] || combine[0]==GL_INTERPOLATE_ARB) return simple;
    return texturing[0]?textured:solid;
}
struct Instance { glmatrixf model; Tint color; float frames[4], weights[4]; };
static_assert(sizeof(Instance)==112,"std140 instance layout");
GLuint instanceBuffer;
const char *vs=R"GLSL(
precision highp float;
layout(location=0) in vec3 position;
layout(location=1) in vec3 uv;
layout(location=2) in vec4 color;
layout(location=3) in vec3 uv2;
uniform mat4 projection, modelview, texmat[2];
out vec4 vertexColor;
out vec3 tex0,tex1;
out float depth;
#ifdef MODEL
struct Instance { mat4 model; vec4 color; vec4 frames; vec4 weights; };
layout(std140) uniform Models { Instance data[32]; };
uniform highp sampler2D positions;
vec3 pose(float offset){
 int i=int(offset)+gl_VertexID;
 return texelFetch(positions,ivec2(i&255,i>>8),0).xyz;
}
#endif
void main(){
#ifdef MODEL
 Instance inst=data[gl_InstanceID];
 vec3 a=pose(inst.frames.x), b=pose(inst.frames.y);
 vec3 p=a+inst.weights.x*(b-a);
 if(inst.weights.z<1.0){
    vec3 c=pose(inst.frames.z), d=pose(inst.frames.w);
    vec3 prev=c+inst.weights.y*(d-c);
    p=prev+inst.weights.z*(p-prev);
 }
 vec4 eye=inst.model*vec4(p,1.);
 vertexColor=inst.color;
#else
 vec4 eye=modelview*vec4(position,1.);
 vertexColor=color;
#endif
 gl_Position=projection*eye;
 depth=abs(eye.z);
 tex0=(texmat[0]*vec4(uv,1.)).xyw;
 tex1=(texmat[1]*vec4(uv2,1.)).xyw;
}
)GLSL";
const char *fs=R"GLSL(
precision highp float;
in vec4 vertexColor;
in vec3 tex0,tex1;
in float depth;
uniform sampler2D image0,image1;
uniform vec4 fogParams,fogColor,params,constantColor;
out vec4 result;
void main(){
 vec4 c=vertexColor;
#ifdef OPAQUE
 c*=texture(image0,tex0.xy)*vec4(vec3(params.x),1.);
#elif !defined(SOLID_COLOR)
 if(params.x>0.){
    vec4 t=textureProj(image0,tex0);
    if(params.y==1.){
       float m=textureProj(image1,tex1).a;
       c=vec4(c.rgb*t.rgb,c.a)*m*4.;
    } else if(params.y==2.){
       c=vec4(mix(t.rgb,constantColor.rgb,c.a),constantColor.a*(1.-c.a));
    } else if(params.y==3.){
       vec4 r=textureProj(image1,tex1);
       c=vec4(mix(mix(t.rgb,constantColor.rgb,constantColor.a),r.rgb,c.a),t.a*c.a*r.a);
    } else c*=t*vec4(vec3(params.x),1.);
 }
 if(c.a<=params.z) discard;
#endif
 c=clamp(c,0.,1.);
 if(fogParams.z>0.) c.rgb=mix(c.rgb,fogColor.rgb,clamp((depth-fogParams.x)*fogParams.y,0.,1.));
 result=c;
}
)GLSL";
void initProgram(Pipeline &p,const char *defines)
{
    p.program=glCreateProgram();
    for(GLenum stage : {GL_VERTEX_SHADER,GL_FRAGMENT_SHADER})
    {
        GLuint shader=glCreateShader(stage);
        const char *code[]={"#version 300 es\n",defines,stage==GL_VERTEX_SHADER?vs:fs};
        glShaderSource(shader,3,code,NULL);
        glCompileShader(shader);
        GLint ok; glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        if(!ok){ char log[2048]; glGetShaderInfoLog(shader,sizeof(log),NULL,log); fatal("GLES shader: %s",log); }
        glAttachShader(p.program,shader); glDeleteShader(shader);
    }
    glLinkProgram(p.program);
    GLint ok; glGetProgramiv(p.program,GL_LINK_STATUS,&ok);
    if(!ok){ char log[2048]; glGetProgramInfoLog(p.program,sizeof(log),NULL,log); fatal("GLES link: %s",log); }
    auto loc=[&](const char *s){return glGetUniformLocation(p.program,s);};
    glUseProgram(p.program);
    glUniform1i(loc("image0"),0); glUniform1i(loc("image1"),1);
    if(&p==&animated) glUniform1i(loc("positions"),2);
    p.mv=loc("modelview"); p.proj=loc("projection"); p.texmat=loc("texmat[0]"); p.texmat1=loc("texmat[1]");
    p.params=loc("params"); p.fog=loc("fogParams"); p.fogcolor=loc("fogColor"); p.constant=loc("constantColor");
}
void setup(Pipeline &p)
{
    static GLuint active;
    if(active!=p.program) { glUseProgram(p.program); active=p.program; }
    auto matrix=[&](int loc,glmatrixf &old,const glmatrixf &value)
    {
        if(loc>=0 && (!p.ready || memcmp(old.v,value.v,sizeof(old.v))))
        {
            glUniformMatrix4fv(loc,1,GL_FALSE,value.v);
            old=value;
        }
    };
    auto uniform=[&](int loc,Tint &old,Tint value)
    {
        if(loc>=0 && (!p.ready || memcmp(&old,&value,sizeof(value))))
        {
            glUniform4fv(loc,1,&value.r);
            old=value;
        }
    };
    matrix(p.proj,p.lastProj,matrices[1].top());
    matrix(p.mv,p.lastMV,matrices[0].top());
    matrix(p.texmat,p.lastTex[0],matrices[2].top());
    if(&p==&simple) matrix(p.texmat1,p.lastTex[1],matrices[3].top());
    uniform(p.fogcolor,p.lastColor,fogColor);
    uniform(p.constant,p.lastConstant,constantColor);
    uniform(p.fog,p.lastFog,{fogNear,1.f/max(.00001f,fogFar-fogNear),float(fogEnabled),0});
    int effect=combine[0]==GL_INTERPOLATE_ARB ? (texturing[1]?3:2) : texturing[1]?1:0;
    uniform(p.params,p.lastParams,{float(texturing[0]?scale[0]:0),float(effect),alpha?alphaRef:-1,0});
    p.ready=true;
}
void pointer(int id,int size,GLenum type,int stride,const void *data)
{

    attrs[id]={size,type,stride,data,vertexBuffer,attrs[id].enabled};
}
void array(int id,int size,GLenum type,int stride,const void *data)
{
    glEnableVertexAttribArray(id);
    glVertexAttribPointer(id,size,type,type==GL_UNSIGNED_BYTE,stride,data);
}
void arrays()
{
    setup(pipeline());
    loopi(4)
    {
        Attribute &a=attrs[i];
        if(!a.enabled) glDisableVertexAttribArray(i);
        else
        {
            glBindBuffer(GL_ARRAY_BUFFER,a.buffer);
            array(i,a.size,a.type,a.stride,a.data);
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER,0);
    if(!attrs[2].enabled) glVertexAttrib4fv(2,&tint.r);
}
void submit(GLenum mode,int first,int count)
{
    if(mode==GL_QUADS)
    {
        static vector<ushort> idx;
        while(count>=4)
        {
            int size=min(count/4,16383);
            while(idx.length()<size*6)
            {
                int base=idx.length()/6*4;
                for(int j : {0,1,2,0,2,3}) idx.add(base+j);
            }
            if(first==0) glDrawElements(GL_TRIANGLES,size*6,GL_UNSIGNED_SHORT,idx.getbuf());
            else for(int i=0;i<size;i++) glDrawArrays(GL_TRIANGLE_FAN,first+4*i,4);
            first+=size*4; count-=size*4;
        }
    }
    else glDrawArrays(mode,first,count);
}
}
void mobileVertexBuffer(GLuint id){vertexBuffer=id; glBindBuffer(GL_ARRAY_BUFFER,id);}
void mobileInit()
{
    for(auto &m:matrices){m.depth=0;m.top().identity();}
    matrixMode=GL_MODELVIEW;
    if(simple.program) return;
    initProgram(simple,"");
    initProgram(animated,"#define MODEL\\n#define OPAQUE\\n");
    initProgram(textured,"#define OPAQUE\\n");
    initProgram(solid,"#define SOLID_COLOR\\n");

    glGenBuffers(1,&instanceBuffer);
}
void mobileActiveTexture(GLenum t){unit=t-GL_TEXTURE0_ARB;glActiveTexture(t);}
void mobileClientTexture(GLenum t){client=t-GL_TEXTURE0_ARB;}
void mobileEnable(GLenum c)
{
    switch(c){
    case GL_FOG:fogEnabled=true;break;
    case GL_TEXTURE_2D:texturing[unit]=true;break;
    case GL_ALPHA_TEST:alpha=true;break;
    case GL_LINE_SMOOTH:break;
    default:glEnable(c);
    }
}
void mobileDisable(GLenum c)
{
    switch(c){
    case GL_FOG:fogEnabled=false;break;
    case GL_TEXTURE_2D:texturing[unit]=false;break;
    case GL_ALPHA_TEST:alpha=false;break;
    case GL_LINE_SMOOTH:break;
    default:glDisable(c);
    }
}
void mobileGetFloat(GLenum key,float *data)
{
    if(key==GL_MODELVIEW_MATRIX || key==GL_PROJECTION_MATRIX) memcpy(data,matrices[key==GL_PROJECTION_MATRIX].top().v,64);
    else if(key==GL_CURRENT_COLOR) memcpy(data,&tint,16);
    else glGetFloatv(key,data);
}
void mobileDrawArrays(GLenum mode,int first,int n){if(n){arrays();submit(mode,first,n);}}
void mobileDrawElements(GLenum mode,int count,GLenum type,const void *data)
{
    if(!count) return;
    arrays();glDrawElements(mode,count,type,data);
}
void mobileReadPixels(int x,int y,int w,int h,GLenum fmt,GLenum type,void *dst)
{
    if(fmt==GL_RGBA || type!=GL_UNSIGNED_BYTE) {glReadPixels(x,y,w,h,fmt,type,dst); return;}
    
    uchar *rgba=new uchar[size_t(w)*h*4], *out=(uchar*)dst;
    glReadPixels(x,y,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    loopi(w*h){ *out++=rgba[i*4]; if(fmt==GL_RGB){*out++=rgba[i*4+1];*out++=rgba[i*4+2];} }
    delete[] rgba;
}
extern "C" {
void glGetTexImage(GLenum target, GLint level, GLenum format, GLenum type,void *dst)
{
    
    GLint tex,old;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex); glGetIntegerv(0x8CA6,&old);
    GLuint fb;glGenFramebuffers(1,&fb);glBindFramebuffer(0x8D40,fb);
    glFramebufferTexture2D(0x8D40,0x8CE0,target,tex,level);
    
    mobileReadPixels(0,0,minimaplastsize,minimaplastsize,format,type,dst);
    glBindFramebuffer(0x8D40,old);glDeleteFramebuffers(1,&fb);
}
void glClearDepth(double d){glClearDepthf(d);}
void glMatrixMode(GLenum m){matrixMode=m;}
void glLoadIdentity(){stack().top().identity();}
void glLoadMatrixf(const float *v){memcpy(stack().top().v,v,64);}
void glMultMatrixf(const float *v){stack().apply(v);}
void glPushMatrix(){auto &s=stack(); if(s.depth>=31) fatal("Matrix stack overflow"); s.m[s.depth+1]=s.top();++s.depth;}
void glPopMatrix(){if(stack().depth) --stack().depth;}
void glTranslatef(float x,float y,float z){glmatrixf m;m.identity();m.translate(x,y,z);stack().apply(m.v);}
void glScalef(float x,float y,float z){stack().top().scale(x,y,z);}
void glRotatef(float angle,float x,float y,float z)
{
    glmatrixf m;m.identity();float a=angle*RAD;
    if(x)m.rotate_around_x(x*a);else if(y)m.rotate_around_y(y*a);else m.rotate_around_z(z*a);
    stack().apply(m.v);
}
void glOrtho(double l,double r,double b,double t,double n,double f)
{
    glmatrixf m;m.identity();m.scale(2/(r-l),2/(t-b),-2/(f-n));
    m.translate(-(r+l)/(r-l),-(t+b)/(t-b),-(f+n)/(f-n)); stack().apply(m.v);
}
void glFrustum(double l,double r,double b,double t,double n,double f)
{
    glmatrixf m;m.identity();m[0]=2*n/(r-l);m[5]=2*n/(t-b);
    m[8]=(r+l)/(r-l);m[9]=(t+b)/(t-b);m[10]=-(f+n)/(f-n);m[11]=-1;
    m[14]=-2*f*n/(f-n);m[15]=0;stack().apply(m.v);
}
void glColor4f(float r,float g,float b,float a){tint={r,g,b,a};}
void glColor3f(float r,float g,float b){glColor4f(r,g,b,1);}
void glColor3d(double r,double g,double b){glColor3f(r,g,b);}
void glColor4ub(uchar r,uchar g,uchar b,uchar a){glColor4f(r/255.f,g/255.f,b/255.f,a/255.f);}
void glColor4ubv(const uchar *v){glColor4ub(v[0],v[1],v[2],v[3]);}
void glColor3ub(uchar r,uchar g,uchar b){glColor4ub(r,g,b,255);}
void glTexCoord2f(float s,float t){uv[0]=s;uv[1]=t;}
void glTexCoord2i(int s,int t){glTexCoord2f(s,t);}
void glVertex3f(float x,float y,float z){immediate.add({x,y,z,uv[0],uv[1],tint});}
void glVertex3fv(const float *v){glVertex3f(v[0],v[1],v[2]);}
void glVertex2f(float x,float y){glVertex3f(x,y,0);}
void glVertex2d(double x,double y){glVertex2f(x,y);}
void glBegin(GLenum mode){primitive=mode;immediate.setsize(0);}
void glEnd()
{
    if(immediate.empty())return;
    setup(pipeline());
    glBindBuffer(GL_ARRAY_BUFFER,0);
    int stride=sizeof(StreamVertex);
    StreamVertex *v=immediate.getbuf();
    array(0,3,GL_FLOAT,stride,&v->x);
    array(1,2,GL_FLOAT,stride,&v->u);
    array(2,4,GL_FLOAT,stride,&v->color);
    glDisableVertexAttribArray(3);
    submit(wire && primitive==GL_QUADS ? GL_LINE_LOOP : primitive,0,immediate.length());
}
void glPolygonMode(GLenum,GLenum mode){wire=mode==GL_LINE;}
void glFogf(GLenum k,float value){if(k==GL_FOG_START)fogNear=value;else if(k==GL_FOG_END)fogFar=value;}
void glFogi(GLenum k,int value){glFogf(k,value);}
void glFogfv(GLenum k,const float *v){if(k==GL_FOG_COLOR) memcpy(&fogColor,v,16);}
void glAlphaFunc(GLenum,float value){alphaRef=value;}
void glTexEnvi(GLenum,GLenum k,int value)
{
    if(k==GL_TEXTURE_ENV_MODE && value==GL_MODULATE)combine[unit]=0;
    if(k==GL_COMBINE_RGB_ARB)combine[unit]=value;
    if(k==GL_RGB_SCALE_ARB)scale[unit]=value;
}
void glTexEnvfv(GLenum,GLenum,const float *v){if(unit==0)memcpy(&constantColor,v,16);}
void glShadeModel(GLenum){}
void glEnableClientState(GLenum e){if(e==GL_VERTEX_ARRAY)attrs[0].enabled=true;else if(e==GL_COLOR_ARRAY)attrs[2].enabled=true;else if(e==GL_TEXTURE_COORD_ARRAY)attrs[client?3:1].enabled=true;}
void glDisableClientState(GLenum e){if(e==GL_VERTEX_ARRAY)attrs[0].enabled=false;else if(e==GL_COLOR_ARRAY)attrs[2].enabled=false;else if(e==GL_TEXTURE_COORD_ARRAY)attrs[client?3:1].enabled=false;}
void glVertexPointer(int n,GLenum t,int s,const void *v){pointer(0,n,t,s,v);}
void glTexCoordPointer(int n,GLenum t,int s,const void *v){pointer(client?3:1,n,t,s,v);}
void glColorPointer(int n,GLenum t,int s,const void *v){pointer(2,n,t,s,v);}
void glNormalPointer(GLenum,int,const void*){}
}

bool mobileBatching;
bool mobileVisible(const vec &low,const vec &high)
{
    glmatrixf m;
    m.mul(matrices[1].top(),matrices[0].top());
    loopi(3) for(int sign : {-1,1})
    {
        float distance=m[15]+sign*m[12+i];
        loopj(3)
        {
            float coef=m[4*j+3]+sign*m[4*j+i];
            distance+=coef*(coef>0 ? high[j] : low[j]);
        }
        if(distance<-.01f) return false;
    }
    return true;
}
void MobileMesh::clear()
{
    if(positions) glDeleteTextures(1,&positions);
    if(uv) glDeleteBuffers(1,&uv);
    if(indices) glDeleteBuffers(1,&indices);
    positions=uv=indices=0;
}
namespace {
struct Group
{
    MobileMesh *mesh;
    GLuint skin;
    int stride,n,count;
    GLenum mode;
    Instance data[32];
};
Group groups[32];
int groupCount;
}
void mobileFlush()
{
    if(!groupCount) return;
    setup(animated);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(2);
    glDisableVertexAttribArray(3);
    glBindBuffer(0x8A11,instanceBuffer);
    glBindBufferBase(0x8A11,0,instanceBuffer);
    loopi(groupCount)
    {
        Group &g=groups[i];
        glBufferData(0x8A11,sizeof(g.data),g.data,GL_STREAM_DRAW);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D,g.mesh->positions);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,g.skin);
        glBindBuffer(GL_ARRAY_BUFFER,g.mesh->uv);
        array(1,2,GL_FLOAT,g.stride,NULL);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,g.mesh->indices);
        glDrawElementsInstanced(g.mode,g.n,GL_UNSIGNED_SHORT,NULL,g.count);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    groupCount=0;
}
void mobileSubmit(MobileMesh &mesh,const void *verts,int count,int frames,const void *coords,int stride,const ushort *idx,int n,GLenum mode,GLuint tex,int a,int b,float t,int c,int d,float s,float blend)
{
    if(!mesh.positions)
    {
        int h=(count*frames+255)/256;
        vec *pixels=new vec[h*256];
        memcpy(pixels,verts,count*frames*sizeof(vec));
        glActiveTexture(GL_TEXTURE2);
        glGenTextures(1,&mesh.positions);
        glBindTexture(GL_TEXTURE_2D,mesh.positions);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,0x8815,256,h,0,GL_RGB,GL_FLOAT,pixels);
        delete[] pixels;
        glActiveTexture(GL_TEXTURE0);
        glGenBuffers(1,&mesh.uv);
        glBindBuffer(GL_ARRAY_BUFFER,mesh.uv);
        glBufferData(GL_ARRAY_BUFFER,count*stride,coords,GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,0);
        glGenBuffers(1,&mesh.indices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.indices);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,n*sizeof(ushort),idx,GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    }
    int i=0;
    while(i<groupCount && (groups[i].mesh!=&mesh || groups[i].skin!=tex)) ++i;
    if(i==groupCount)
    {
        Group &g=groups[groupCount++];
        g.mesh=&mesh; g.skin=tex; g.stride=stride; g.n=n; g.mode=mode; g.count=0;
    }
    Group &g=groups[i];
    g.data[g.count++]={matrices[0].top(),tint,{float(a*count),float(b*count),float(c*count),float(d*count)},{t,s,blend,0}};
    if(g.count==32 || groupCount==32) mobileFlush();
}
#endif
