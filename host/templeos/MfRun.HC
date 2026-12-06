// The runner for TempleOS: host/mfrun.c and host/mfwindow.c, in HolyC, around nanoFahr's VM translated into HolyC. See README.md.
//
//   #include "NfFloat"  #include "NfVm"  #include "NfRun"   from nanoFahr's templeos/
//   #include "MfRun"
//   MfRun("FIRE.NFB");
//
// The file is what mfc writes: bytecode from mfc --nfb, or a built program, the runner then the bytecode then its length and
// "MFAHRBIN", from which the bytecode is taken as host/mfrun.c takes it. It is loaded as mfrun loads it, with its limits: no fuel
// limit, 4 GiB of memory and of I/O, 16 capabilities, the f64 module; and it is offered what mfrun with a window offers:
//
//   1  hostio: write the input bytes; to the serial port here, as the screen belongs to the window
//   2  hostio: read; there is no input, so nothing
//   3  host:   window_open(w, h), 0 or all ones
//   4  hostio: window_show(rgba), a w*h*4 frame, drawn scaled up as far as the screen allows
//   5  hostio: poll_event, 32 bytes: kind, key, x, y. Esc and q are quit, kind 1, once; another key is kind 2
//
// Every check before a host runs is the VM's. These functions read only what the program gave them, and trust no size.
//
// THE SCREEN. TempleOS draws 640x480 in sixteen colours, which would band fire's 256 shades. QEMU's and Bochs's video card has the
// DISPI registers, which set a linear framebuffer mode with no BIOS call; this sets 32 bits a pixel and writes the frame straight
// into the card's memory, found from its PCI BAR0. TempleOS's own windows keep drawing planar VGA through the legacy window at
// 0xA0000, which is the first 64 KB of the card's memory, so the visible page is moved MF_SKIP rows down, out of its way. The mode
// is put back when the program ends. Real hardware has no DISPI registers: there it says so and does not open the window.

#define MF_TABLE_LEN	16
#define MF_HEADER_BYTES	56
#define MF_TRAILER	16
#define MF_EVENT_BYTES	32
#define MF_SCREEN_W	1024
#define MF_SCREEN_H	768
#define MF_SKIP		32
#define DISPI_IX	0x01CE
#define DISPI_DA	0x01CF

I64 mf_w=0,mf_h=0,mf_scale=1,mf_left=0,mf_top=0,mf_sw=0,mf_sh=0,mf_frames=0;
Bool mf_open=FALSE,mf_quit_told=FALSE;
U8 *mf_fb=NULL;
F64 mf_t0=0;

U0 MfDispi(I64 index,I64 val)
{
  OutU16(DISPI_IX,index);
  OutU16(DISPI_DA,val);
}

Bool MfDispiThere()
{
  I64 id;
  OutU16(DISPI_IX,0);
  id=InU16(DISPI_DA);
  return 0xB0C0<=id<=0xB0C5;
}

// The video card's linear framebuffer, from its PCI BAR0: the first display controller found.
U8 *MfFrameBuffer()
{
  I64 bus,dev,fun;
  U32 vend;
  for (bus=0;bus<4;bus++)
    for (dev=0;dev<32;dev++)
      for (fun=0;fun<2;fun++) {
	vend=PCIReadU32(bus,dev,fun,0);
	if (vend!=0xFFFFFFFF && vend && PCIReadU32(bus,dev,fun,8)>>16==0x0300)
	  return (PCIReadU32(bus,dev,fun,0x10)&~0xF)(U8 *);
      }
  return NULL;
}

// Back to the 640x480, sixteen colour, planar screen TempleOS is still drawing for, offsets and all.
U0 MfWindowClose()
{
  if (!mf_open)
    return;
  // Three steps, each found by trying without it. A 4-bit mode first: setting the 32-bit one changed the VGA graphics
  // controller's shift mode, and only a 4-bit mode changes it back. Then DISPI off, which hands the card back to the VGA
  // registers, as a 640x480x4 DISPI mode left on scans the planes at four times the pitch and tiles the desktop; the offsets go
  // back first, as DISPI keeps them. Then VGAFlush, as TempleOS writes only what it thinks has changed, and the frame is still
  // in the card's memory.
  MfDispi(4,0);
  MfDispi(1,640);
  MfDispi(2,480);
  MfDispi(3,4);
  MfDispi(4,0x41);
  MfDispi(6,640);
  MfDispi(7,480);
  MfDispi(8,0);
  MfDispi(9,0);
  MfDispi(4,0);
  VGAFlush;
  mf_open=FALSE;
}

U64 MfWindowOpen(U64 w,U64 h)
{
  U8 *base;
  if (mf_open || !w || !h || w>MF_SCREEN_W || h>MF_SCREEN_H || !MfDispiThere)
    return 0xFFFFFFFFFFFFFFFF;
  base=MfFrameBuffer;
  if (!base)
    return 0xFFFFFFFFFFFFFFFF;
  mf_w=w;
  mf_h=h;
  mf_scale=1;
  while (w*(mf_scale+1)<=MF_SCREEN_W && h*(mf_scale+1)<=MF_SCREEN_H && mf_scale<2)
    mf_scale++;
  // The smallest of the usual modes that holds the scaled frame, the frame in its middle.
  if (w*mf_scale<=640 && h*mf_scale<=480) {
    mf_sw=640;
    mf_sh=480;
  } else if (w*mf_scale<=800 && h*mf_scale<=600) {
    mf_sw=800;
    mf_sh=600;
  } else {
    mf_sw=1024;
    mf_sh=768;
  }
  mf_left=(mf_sw-w*mf_scale)/2;
  mf_top=(mf_sh-h*mf_scale)/2;
  MfDispi(4,0);
  MfDispi(1,mf_sw);
  MfDispi(2,mf_sh);
  MfDispi(3,32);
  MfDispi(4,0x41);	// enabled, linear framebuffer
  MfDispi(6,mf_sw);
  MfDispi(7,mf_sh+MF_SKIP);
  MfDispi(8,0);
  MfDispi(9,MF_SKIP);
  mf_fb=base+MF_SKIP*mf_sw*4;
  MemSet(mf_fb,0,mf_sw*mf_sh*4);
  mf_open=TRUE;
  mf_frames=0;
  mf_t0=tS;
  return 0;
}

// RGBA in, BGRX out, each pixel mf_scale by mf_scale.
U64 MfWindowShow(U8 *rgba,U64 len)
{
  I64 x,y,i,j,row;
  U32 px,*line,*dst;
  U8 *src;
  U8 msg[128];
  if (!mf_open || len!=mf_w*mf_h*4)
    return 0xFFFFFFFFFFFFFFFF;
  for (y=0;y<mf_h;y++) {
    src=rgba+y*mf_w*4;
    line=mf_fb(U32 *)+(mf_top+y*mf_scale)*mf_sw+mf_left;
    dst=line;
    for (x=0;x<mf_w;x++) {
      px=src[0]<<16|src[1]<<8|src[2];
      for (i=0;i<mf_scale;i++)
	*dst++=px;
      src+=4;
    }
    for (j=1;j<mf_scale;j++) {
      row=mf_sw*j;
      MemCpy(line+row,line,mf_w*mf_scale*4);
    }
  }
  mf_frames++;
  StrPrint(msg,"frame %d at %d ms",mf_frames,ToI64((tS-mf_t0)*1000));
  NfSerStr(msg);
  NfSerPut('\n');
  return 0;
}

U0 MfWord(U8 *out,I64 index,I64 v)
{
  I64 i;
  for (i=0;i<8;i++)
    out[index*8+i]=v>>(8*i)&255;
}

U64 MfPollEvent(U8 *out,U64 limit,U64 *out_len)
{
  I64 ch=0,sc=0;
  *out_len=0;
  if (!mf_open || limit<MF_EVENT_BYTES)
    return 0xFFFFFFFFFFFFFFFF;
  MemSet(out,0,MF_EVENT_BYTES);
  *out_len=MF_EVENT_BYTES;
  // TempleOS multitasks cooperatively, and keys reach this task through the window manager, a task of its own: without a
  // Yield here, a program that never stops running never sees one.
  Yield;
  if (ScanKey(&ch,&sc)) {
    if ((ch==CH_ESC || ch=='q') && !mf_quit_told) {
      mf_quit_told=TRUE;
      MfWord(out,0,1);
      return 1;
    }
    MfWord(out,0,2);
    MfWord(out,1,ch);
    return 1;
  }
  return 0;
}

U64 MfHost(U8 *ctx,U32 cap,U64 a0,U64 a1)
{
  no_warn ctx;
  if (cap==3)
    return MfWindowOpen(a0,a1);
  return 0;
}

U64 MfHostIo(U8 *ctx,U32 cap,U64 arg,U8 *buf,U64 in_len,U64 out_limit,U64 *out_len)
{
  U64 i;
  no_warn ctx,arg;
  *out_len=0;
  if (cap==1) {
    for (i=0;i<in_len;i++)
      NfSerPut(buf[i]);
    return in_len;
  }
  if (cap==4)
    return MfWindowShow(buf,in_len);
  if (cap==5)
    return MfPollEvent(buf,out_limit,out_len);
  return 0;
}

// Runs what mfc built, in the file at path. Returns what mfrun would exit with: the program's status modulo 256, 125 for a refused
// file, 126 for a trap, 2 if the file cannot be read or does not fit.
I64 MfRun(U8 *path)
{
  I64 size=0,r,i,ret;
  U8 *file,*code,*mem,*io,*granted,*p,line[256];
  U64 len=0,cap;
  F64 secs;
  nf_limits lim;
  nf_image img;
  nf_prog prog;
  nf_state st;

  file=FileRead(path,&size);
  if (!file) {
    StrPrint(line,"%s: cannot read it",path);
    NfSay(line);
    return 2;
  }
  code=file;
  if (size>=MF_TRAILER && !MemCmp(file+size-8,"MFAHRBIN",8)) {	// a built program: the bytecode is before the trailer
    for (i=0;i<8;i++)
      len|=file[size-MF_TRAILER+i]<<(8*i);
    if (len>size-MF_TRAILER) {
      StrPrint(line,"%s: refused: the program's length is wrong",path);
      NfSay(line);
      Free(file);
      return 125;
    }
    code=file+size-MF_TRAILER-len;
    size=len;
  }
  lim.max_code=0xFFFFFFFFFFFFFFFF;
  lim.max_mem=1<<32;
  lim.max_io=1<<32;
  lim.max_caps=MF_TABLE_LEN;
  lim.allow_modules=NF_MODULES_BUILT;
  r=nf_parse(code,size,&lim,&img);
  if (r==NF_FILE_OK)
    for (i=0;i<img.cap_count;i++) {
      p=code+MF_HEADER_BYTES+4*i;
      cap=p[0]|p[1]<<8|p[2]<<16|p[3]<<24;
      if (!(1<=cap<=5))
	r=NF_FILE_DENIED;
    }
  if (r!=NF_FILE_OK) {
    StrPrint(line,"%s: refused: %s",path,NfRefusal(r));
    NfSay(line);
    Free(file);
    return 125;
  }
  mem=MAlloc(img.mem_size+8);
  io=MAlloc(img.io_cap+8);
  granted=CAlloc(MF_TABLE_LEN);
  if (!mem || !io) {
    StrPrint(line,"%s: out of memory",path);
    NfSay(line);
    Free(file);
    return 2;
  }
  for (i=0;i<img.cap_count;i++) {
    p=code+MF_HEADER_BYTES+4*i;
    granted[p[0]|p[1]<<8|p[2]<<16|p[3]<<24]=1;
  }
  MemCpy(mem,code+img.data_off,img.data_len);
  MemSet(mem+img.data_len,0,img.mem_size-img.data_len);
  prog.code=code+img.code_off;
  prog.code_len=img.code_len;
  prog.mem=mem;
  prog.mem_size=img.mem_size;
  prog.granted=granted;
  prog.granted_len=MF_TABLE_LEN;
  prog.host=&MfHost;
  prog.host_ctx=NULL;
  prog.host_io=&MfHostIo;
  prog.io_buf=io;
  prog.io_cap=img.io_cap;
  prog.modules=img.modules;
  MemSet(&st,0,sizeof(nf_state));
  st.fuel=0xFFFFFFFFFFFFFFFF;
  st.status=NF_RUNNING;
  mf_quit_told=FALSE;

  while (st.status==NF_RUNNING)
    nf_step(&prog,&st);

  secs=tS-mf_t0;
  MfWindowClose;
  if (mf_frames) {
    StrPrint(line,"%s: %d frames in %d ms, %d.%03d frames a second",path,mf_frames,ToI64(secs*1000),
	  ToI64(mf_frames/secs),ToI64(mf_frames/secs*1000)%1000);
    NfSay(line);
  }
  if (st.status==NF_HALTED) {
    ret=st.halt_code&255;
    StrPrint(line,"%s: ended with status %d",path,ret);
  } else {
    ret=126;
    StrPrint(line,"%s: stopped at instruction %d: %s",path,st.pc,NfStatusName(st.status));
  }
  NfSay(line);
  Free(granted);
  Free(io);
  Free(mem);
  Free(file);
  return ret;
}
