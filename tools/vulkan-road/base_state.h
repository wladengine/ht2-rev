// Opaque RGB565 road materials. Unhandled state stays with D2GI.
struct BaseUniform {
  float global[4], ambient[4], fogColor[4], detail[4];
  struct Lamp { float pos[4], dir[4], diffuse[4], ambient[4], atten[4], cone[4]; } lights[8];
};
struct BaseBatch {
  const ColorVertex* vertices;
  const ColorLight* sources;
  ColorParams params;
  BaseUniform uniforms{};
  ComPtr<IDirect3DBaseTexture9> detail;
  unsigned anisotropy=1;
};
static bool readBaseState(IDirect3DDevice9* d, BaseBatch& batch) {
  auto rs=[&](D3DRENDERSTATETYPE t){ DWORD x=~0u; d->GetRenderState(t,&x); return x; };
  auto ts=[&](DWORD i,D3DTEXTURESTAGESTATETYPE t){ DWORD x=~0u; d->GetTextureStageState(i,t,&x); return x; };
  auto ss=[&](D3DSAMPLERSTATETYPE t){ DWORD x=~0u; d->GetSamplerState(0,t,&x); return x; };
  D3DMATERIAL9 mat{};
  ComPtr<IDirect3DBaseTexture9> tex;
  D3DSURFACE_DESC td{};
  if(FAILED(d->GetMaterial(&mat)) || FAILED(d->GetTexture(0,&tex)) || !tex || tex->GetType()!=D3DRTYPE_TEXTURE ||
     FAILED(static_cast<IDirect3DTexture9*>(tex.Get())->GetLevelDesc(0,&td)) || td.Format!=D3DFMT_R5G6B5 ||
     ts(0,D3DTSS_COLOROP)!=D3DTOP_MODULATE ||
     ts(0,D3DTSS_COLORARG1)!=D3DTA_TEXTURE || ts(0,D3DTSS_COLORARG2)!=D3DTA_DIFFUSE ||
     ts(0,D3DTSS_TEXCOORDINDEX)!=0 || ts(0,D3DTSS_TEXTURETRANSFORMFLAGS)!=0 ||
     ss(D3DSAMP_ADDRESSU)!=D3DTADDRESS_WRAP || ss(D3DSAMP_ADDRESSV)!=D3DTADDRESS_WRAP ||
     ss(D3DSAMP_SRGBTEXTURE) || ss(D3DSAMP_MAXMIPLEVEL) || ss(D3DSAMP_MIPMAPLODBIAS) ||
     rs(D3DRS_ZFUNC)!=D3DCMP_LESSEQUAL || rs(D3DRS_CULLMODE)!=D3DCULL_CW ||
     rs(D3DRS_ALPHATESTENABLE) || rs(D3DRS_STENCILENABLE) || rs(D3DRS_SRGBWRITEENABLE) ||
     rs(D3DRS_DEPTHBIAS) || rs(D3DRS_SLOPESCALEDEPTHBIAS) || rs(D3DRS_CLIPPLANEENABLE) ||
     rs(D3DRS_COLORWRITEENABLE)!=15 || !rs(D3DRS_LIGHTING) ||
     mat.Diffuse.a!=1 || mat.Emissive.r || mat.Emissive.g || mat.Emissive.b ||
     (rs(D3DRS_FOGENABLE) && (rs(D3DRS_FOGTABLEMODE)!=D3DFOG_NONE || rs(D3DRS_FOGVERTEXMODE)!=D3DFOG_LINEAR)) ||
     (rs(D3DRS_SPECULARENABLE) && (mat.Specular.r || mat.Specular.g || mat.Specular.b))) return false;
  if(ts(1,D3DTSS_COLOROP)!=D3DTOP_DISABLE) {
    if(ts(1,D3DTSS_COLOROP)!=D3DTOP_BLENDFACTORALPHA || ts(1,D3DTSS_COLORARG1)!=D3DTA_TEXTURE ||
       ts(1,D3DTSS_COLORARG2)!=D3DTA_CURRENT || ts(1,D3DTSS_ALPHAOP)!=D3DTOP_SELECTARG2 ||
       ts(1,D3DTSS_TEXCOORDINDEX)!=1 || ts(1,D3DTSS_TEXTURETRANSFORMFLAGS) ||
       ts(2,D3DTSS_COLOROP)!=D3DTOP_DISABLE || FAILED(d->GetTexture(1,&batch.detail)) || !batch.detail)
      return false;
    batch.uniforms.detail[0]=(rs(D3DRS_TEXTUREFACTOR)>>24)/255.f;
  }
  auto unpack=[](DWORD c,float* out){ for(unsigned i=0;i<3;i++) out[i]=((c>>(16-8*i))&255)/255.f; };
  auto& u=batch.uniforms;
  unpack(rs(D3DRS_AMBIENT),u.global);
  memcpy(u.ambient,&mat.Ambient,12);
  for(unsigned i=0;i<3;i++) u.global[i]*=u.ambient[i];
  u.ambient[3]=rs(D3DRS_NORMALIZENORMALS)!=0;
  unpack(rs(D3DRS_FOGCOLOR),u.fogColor);
  u.fogColor[3]=rs(D3DRS_RANGEFOGENABLE)!=0;
  batch.anisotropy=ss(D3DSAMP_MAXANISOTROPY);
  if(ss(D3DSAMP_MINFILTER)!=D3DTEXF_ANISOTROPIC || ss(D3DSAMP_MAGFILTER)!=D3DTEXF_ANISOTROPIC ||
     (tex->GetLevelCount()>1 && ss(D3DSAMP_MIPFILTER)!=D3DTEXF_LINEAR)) return false;
  unsigned active=0;
  for(unsigned id=0;id<255;++id) {
    BOOL on=FALSE;
    if(FAILED(d->GetLightEnable(id,&on)) || !on) continue;
    D3DLIGHT9 l{};
    if(active==8 || FAILED(d->GetLight(id,&l))) return false;
    auto& out=u.lights[active++];
    memcpy(out.pos,&l.Position,12); out.pos[3]=l.Range;
    memcpy(out.dir,&l.Direction,12); out.dir[3]=float(l.Type);
    memcpy(out.diffuse,&l.Diffuse,12); memcpy(out.ambient,&l.Ambient,12);
    out.atten[0]=l.Attenuation0;out.atten[1]=l.Attenuation1;out.atten[2]=l.Attenuation2;
    out.cone[0]=cosf(l.Theta*.5f);out.cone[1]=cosf(l.Phi*.5f);out.cone[2]=l.Falloff;
  }
  u.global[3]=float(active);
  return true;
}
