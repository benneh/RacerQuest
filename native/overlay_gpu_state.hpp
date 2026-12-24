// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <GLES3/gl3.h>
#include <utility>
namespace rq::detail {
struct OverlayGpuState {
    GLint shader,vao,active,array,texture,sampler0,sampler1,unpack,viewport[4];
    GLint srcRgb,dstRgb,srcAlpha,dstAlpha,eqRgb,eqAlpha;
    GLint pixelStore[6];
    static constexpr GLenum stores[]{GL_UNPACK_ALIGNMENT,GL_UNPACK_ROW_LENGTH,GL_UNPACK_IMAGE_HEIGHT,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS,GL_UNPACK_SKIP_IMAGES};
    GLboolean depth,blend,cull,discard,stencil,mask,colour[4];
    OverlayGpuState(){
        glGetIntegerv(GL_CURRENT_PROGRAM,&shader);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glGetIntegerv(GL_VIEWPORT,viewport);
        glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY,&array);glGetIntegerv(GL_SAMPLER_BINDING,&sampler0);
        glActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);glGetIntegerv(GL_SAMPLER_BINDING,&sampler1);
        glGetIntegerv(GL_BLEND_SRC_RGB,&srcRgb);glGetIntegerv(GL_BLEND_DST_RGB,&dstRgb);glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha);glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);glGetIntegerv(GL_BLEND_EQUATION_RGB,&eqRgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqAlpha);
        depth=glIsEnabled(GL_DEPTH_TEST);blend=glIsEnabled(GL_BLEND);cull=glIsEnabled(GL_CULL_FACE);discard=glIsEnabled(GL_RASTERIZER_DISCARD);stencil=glIsEnabled(GL_STENCIL_TEST);glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);glGetBooleanv(GL_COLOR_WRITEMASK,colour);
        for(unsigned i=0;i<6;++i)glGetIntegerv(stores[i],&pixelStore[i]);
    }
    ~OverlayGpuState(){
        glUseProgram(shader);glBindVertexArray(vao);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,array);glBindSampler(0,sampler0);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,texture);glBindSampler(1,sampler1);glActiveTexture(active);
        glBlendFuncSeparate(srcRgb,dstRgb,srcAlpha,dstAlpha);glBlendEquationSeparate(eqRgb,eqAlpha);glDepthMask(mask);glColorMask(colour[0],colour[1],colour[2],colour[3]);
        for(unsigned i=0;i<6;++i)glPixelStorei(stores[i],pixelStore[i]);
        for(auto p:{std::pair<GLenum,GLboolean>{GL_DEPTH_TEST,depth},{GL_BLEND,blend},{GL_CULL_FACE,cull},{GL_RASTERIZER_DISCARD,discard},{GL_STENCIL_TEST,stencil}})if(p.second)glEnable(p.first);else glDisable(p.first);
    }
};
}
