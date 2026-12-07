/* Actual Process transfer branches and interpolator; mock FIFO/LCD only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "BIOS.h"
#include "Menu.h"
#include "Process.h"
#include "Interrupt.h"
#include "NativeWindow.h"
#include "UnifiedCal.h"
static unsigned checks,reads,available=4096,empty_at=UINT32_MAX,sent,rail_at=UINT32_MAX;
static u32 rail_word;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
menu Title[13][4];u8 Current,Detail[14],FlagMeter,FlagFrameMode;
u8 FrameMode,OsBufferLogicFlag,OsChartFlag,CalibrateMode,FPGAsubVer=1,FPGAosFlag=1;
u8 HoldOnNext,BailoutFlag,EnablePaS;
u16 PrevBatLevel,CountUnread,LoBatLevel[2],HiBatLevel[2];
s8 LKa1[10],LKb1[10],LKa3[10],LKb3[10],HKa1[10],HKb1[10],HKa3[10],HKb3[10],Ka3[10],Kb3[10];
u16 LKa2[10],LKb2[10],HKa2[10],HKb2[10];
uc16 Wait[27]={0};vu32 Wait_Cnt;
static unsigned seq,offset_at[2],trig_at,clear_at,trig_service,last_threshold;
static unsigned sums,holds,os_seeds,track_clears;
void SetOffset(u8 ch,u8 range,s16 y){(void)range;(void)y;offset_at[ch]=++seq;}
void Update_Trig(u8 service){trig_service=service;trig_at=++seq;}
void __Set(u8 object,u32 value){
    if(object==FIFO_CLR && value==W_PTR)clear_at=++seq;
    if(object==V_THRESHOLD)last_threshold=value;
}
void ResetSum(void){++sums;}
void ClearHold(u8 ch){(void)ch;++holds;}
void ClearTrackBuff(u8 mode){(void)mode;++track_clears;}
void InitiateOSBuffers(void){++os_seeds;}
int CalNative_Interpolate(int l,int h,unsigned lo,unsigned hi,unsigned mv);
u8 InvertA,InvertB,CalFlag;
s16 LastA_Mid,LastB_Mid,FirstA_Mid,FirstB_Mid;
s8 Ka1[10],Kb1[10];u16 Ka2[10],Kb2[10];s16 A_Posi,B_Posi;
static Y_attr attrs[8];Y_attr *Y_Attr=attrs;
s32 CSVdata(u8,u8,u16,u8);s16 QParam(u8,u16,u8);
u8 OSBufferLogic(void){return OsBufferLogicFlag;}
u8 ChartMode,Options,OSAvg,ShowFFT,Det,DownConvertMode,Update,freerun,FastMode;
u8 native_buffer_pending,BufferRestore,SerialStatus,exitflag,discard,Rdiscard;
u8 RMSdata[2][700],OsFFTData[2][700];
u32 DataBuf[4096],ReverseBitMask,BitMask;u16 TempKp1=1024,JumpCnt,bag_max_buf=4096;
s16 TrigSourceEnable;
u16 get_bag_max_buf(void){return bag_max_buf;}
s16 Xtend;s32 Waste;u8 OsTransferCompleteFlag;
vu8 Tim2Factor;u16 MAX_X=397;
u8 OSBuffer,SubIndex=1,SpiChartFlag,ArrayIndex,Sweep,SweepIndex;
s16 SpiNumBits;const SubTbase TbaseSub[13]={{0}};
u8 ListLogic(void){return 0;}
u8 ChartLogic(void){return 0;}
u8 SpiLogic(void){return 0;}
int Wildcat144_Active(void){return 0;}
u32 __Get(u8 object){(void)object;return 0;}
u32 __Read_FIFO(void){unsigned i=reads++;CHECK(i<4096);return (i==rail_at?rail_word:0x00008281u)|(i>=available || i==empty_at?0x00100000u:0);}
void Send_Data(s16 a,s16 b,s16 c,s16 d,u16 n){(void)a;(void)b;(void)c;(void)d;CHECK(n<392);++sent;}
void Test_NativeProcess(int shift);
void Test_NativeBaseMetadata(void);
static void Capture(unsigned words,int shift)
{
    NativeWindow_Reset();JumpCnt=0;reads=sent=0;available=words;
    Test_NativeProcess(shift);CHECK(reads==4096 && sent==392);
}

static void SupportedLifecycle(void)
{
 static const unsigned bases[]={8,16,19,20,21},kp[]={1024,1024,614,492,246};
 static const unsigned modes[]={AUTO,NORH,SGL};
 unsigned base,mode,source,panel,j,first,last,a,b,old_reads;ViewWindowGeometry view;
 FrameMode=FlagFrameMode=OSBuffer=OsBufferLogicFlag=ShowFFT=Det=DownConvertMode=Options=CalibrateMode=0;
 native_buffer_pending=BufferRestore=0;_1_source=1;_2_source=0;_4_source=0;
 for(base=0;base<5;++base)for(mode=0;mode<3;++mode)for(source=0;source<4;++source)if(source!=1)
 for(panel=0;panel<2;++panel)for(j=0;j<3;++j){
  int shift=bases[base]>16?(int)j*2-2:0;
  _T_base=(s16)bases[base];TempKp1=(u16)kp[base];_Mode=(s16)modes[mode];
  _Tr_source=(s16)source;MAX_X=panel?311:397;FlagMeter=(u8)panel;_X_posi.Value=0;
  _State.Value=RUN;empty_at=UINT32_MAX;Capture(4096,shift);
  if(!Process_NativeOverview(&first,&last) || !NativeWindow_Geometry(MAX_X-MIN_X,&view)){
   fprintf(stderr,"Lifecycle base=%u mode=%u source=%u panel=%u shift=%d\n",bases[base],modes[mode],source,panel,shift);
   CHECK(0);
  }
  CHECK(first>=91 && last<=306 && first<=last);
  _State.Value=HOLD;old_reads=reads;Test_NativeProcess(shift);
  CHECK(reads==old_reads && Process_NativeOverview(&a,&b) && a==first && b==last);
  /* The status bit outside the renderer footprint cannot hide a good view. */
  _State.Value=RUN;empty_at=0;Capture(4096,shift);
  CHECK(Process_NativeOverview(&a,&b) && a==first && b==last);
  /* A genuine invalid endpoint inside the physical viewport must block it. */
  empty_at=(view.window_start_q16/65536u+view.window_end_q16/65536u)/2u;
  Capture(4096,shift);CHECK(!Process_NativeOverview(&a,&b));
  /* A new valid record recovers without changing keys, mode or width. */
  empty_at=UINT32_MAX;Capture(4096,shift);CHECK(Process_NativeOverview(&a,&b) && a==first && b==last);
 }
}
s32 NativeMeterVoltage(u8,int,int,int,int,u32,unsigned,unsigned,u32,unsigned);
u32 NativePulseTime(u32,int);
int NativeTriggerShift(int,int,int,unsigned);
int NativeAutoLevel(int,int,int,int,unsigned,unsigned);
void Test_NormalTrace(s16[2],s16[2],unsigned,unsigned);

static void BatteryBoundary(void)
{
    const u32 word=0x5a5a8182u;
    unsigned mode;
    for(mode=0;mode<4;++mode){
        PrevBatLevel=3700;_State.Value=RUN;_Tr_source=mode==2?4:TRACK1;
        _Mode=mode==3?SCAN:AUTO;_T_base=8;_1_source=_2_source=1;
        _A_Range=_B_Range=0;_1_posi=100;_2_posi=110;ADCoffset=40;
        LoBatLevel[0]=LoBatLevel[1]=2800;HiBatLevel[0]=HiBatLevel[1]=5200;
        LKa2[0]=LKb2[0]=1024;HKa2[0]=HKb2[0]=1536;
        Ka2[0]=Kb2[0]=1024;Ka1[0]=Kb1[0]=0;
        OsBufferLogicFlag=mode==1;FPGAosFlag=0;JumpCnt=11;CountUnread=7;
        DataBuf[0]=word;DataBuf[4095]=word;
        seq=sums=holds=os_seeds=track_clears=last_threshold=0;
        Process_NativeLoaded();
        Process_NativeBattery(3740);CHECK(seq==0 && JumpCnt==11 && PrevBatLevel==3700);
        _State.Value=HOLD;Process_NativeBattery(3900);
        CHECK(seq==0 && JumpCnt==11 && DataBuf[0]==word && Process_NativeAnalog(0).gain==1024);
        _State.Value=RUN;HoldOnNext=1;Process_NativeBattery(3900);CHECK(seq==0);
        HoldOnNext=0;Process_NativeBattery(3900);
        CHECK(seq==4 && offset_at[0]<offset_at[1] && offset_at[1]<trig_at && trig_at<clear_at);
        CHECK(trig_service==(mode==2?0:2));
        CHECK(last_threshold==(mode==3?255u:0u));
        CHECK(!JumpCnt && !CountUnread && Process_NativeIncomplete()==3);
        CHECK(DataBuf[0]==DataBuf[4095] && DataBuf[0]!=word && Ka2[0]==1259 && Kb2[0]==1259);
        CHECK(sums==1 && holds==1 && track_clears==1 && os_seeds==(mode==1));
        CHECK(PrevBatLevel==3900);Process_NativeBattery(3920);CHECK(seq==4);
        reads=0;empty_at=UINT32_MAX;available=4096;
        TrigSourceEnable=0;BitMask=255;ReverseBitMask=~255u;
        bag_max_buf=2;
        TransferFIFO(0,mode==2);CHECK(Process_NativeIncomplete()==3);
        TransferFIFO(1,mode==2);CHECK(Process_NativeIncomplete()==(mode==2?2u:0u));
        if(mode==2){
            TrigSourceEnable=1;BitMask=0xff00u;ReverseBitMask=~0xff00u;
            TransferFIFO(0,1);TransferFIFO(1,1);CHECK(!Process_NativeIncomplete());
        }
        CHECK(Process_NativeAnalog(0).gain==1259);
        if(mode==1){
            CHECK(reads==16 && (DataBuf[0]&255)==129 && ((DataBuf[1]>>16)&255)==129);
        }
    }
    bag_max_buf=4096;_Mode=AUTO;_Tr_source=TRACK1;OsBufferLogicFlag=0;
    puts("PASS Normal supply boundary: HOLD/SINGLE, SCAN, OS restart, alternate A/B and unchanged recordings");
}

static void CalibratedNormal(void)
{
    static const int raw[]={110,130,150,130};
    unsigned inv,probe,i,gain;
    int v,expected;
    s16 trace[2],os[2];
    _State.Value=RUN;ADCoffset=40;_A_Range=0;_B_Range=1;
    _1_posi=100;_2_posi=80;Ka1[0]=10;Kb1[1]=-7;
    Ka2[0]=1280;Kb2[1]=768;A_Posi=90;B_Posi=87;
    attrs[0].SCALE=2000;attrs[1].SCALE=4000;
    Process_NativeLoaded();
    for(inv=0;inv<2;++inv)for(probe=1;probe<=10;probe+=9){
        _1_source=probe==1?1:3;_2_source=_1_source;
        for(i=0;i<4;++i){
            v=raw[i]-40-90;if(inv)v=-v;
            trace[0]=90+v;trace[1]=87;os[0]=trace[0];os[1]=47;
            for(gain=0;gain<=1;++gain){
                int scaled=gain?5*v/4:v;
                s16 points[2]={trace[0],trace[1]},limits[2]={os[0],os[1]};
                CalFlag=(u8)gain;OsBufferLogicFlag=1;
                Test_NormalTrace(points,limits,CalFlag?1280:1024,CalFlag?768:1024);
                CHECK(points[0]==100+scaled && points[1]==80);
                CHECK(limits[0]==points[0] && limits[1]==80-(CalFlag?30:40));
                CHECK(CSVdata(0,inv,0,(u8)raw[i])==scaled*2000*(int)probe);
                CHECK(CSVdata(1,inv,0,127)==0);
            }
        }
        CHECK(CSVdata(0,inv,0,131)==(inv?-2500:2500)*(int)probe);
        CHECK(CSVdata(1,inv,0,0)==(inv?381000:-381000)*(int)probe);
    }
    CHECK(NativeMeterVoltage(VDC,70,110,90,360,800,4,1280,2000,0)==0);
    CHECK(NativeMeterVoltage(VDC,89,92,90,361,0,4,1280,2000,0)==625);
    CHECK(NativeMeterVoltage(VDC,89,92,90,359,0,4,1280,2000,0)==-625);
    CHECK(NativeMeterVoltage(VDC,89,92,90,271,0,3,1024,2000,0)==667);
    CHECK(NativeMeterVoltage(VDC,89,92,90,359,0,4,1280,2000,1)==0);
    CHECK(NativeMeterVoltage(VPP,70,110,90,360,800,4,1280,2000,0)==100000);
    CHECK(NativeMeterVoltage(VPP,32767,-32767,90,360,800,4,1280,2000,0)==0);
    CHECK(NativeMeterVoltage(MIN,70,110,90,360,800,4,1280,2000,0)==-50000);
    CHECK(NativeMeterVoltage(MAX,70,110,90,360,800,4,1280,2000,0)==50000);
    v=NativeMeterVoltage(RMS,70,110,90,360,800,4,1280,2000,0);
    CHECK(v>=35335 && v<=35375);
    CHECK(NativeMeterVoltage(RMS,90,90,90,360,0,4,1280,2000,1)==0);
    CHECK(NativeMeterVoltage(RMS,110,110,90,440,1600,4,1280,2000,0)==50000);
    CHECK(NativeMeterVoltage(VPP,-54,201,-54,0,0,1,2048,4000000,0)==2040000000);
    CHECK(NativeAutoLevel(50,150,100,10,1280,2)==113);
    for(inv=0;inv<2;++inv){
        int min=inv?30:50,max=inv?130:150;
        for(i=1;i<=3;++i){
            int level=NativeAutoLevel(min,max,100,10,1280,i);
            expected=inv?190-25*(int)i:90+25*(int)i;
            CHECK(abs(CalNative_Threshold(level,100,10,1280,40,inv)-expected)<=1);
        }
        CHECK(CalNative_Threshold(32767,100,10,1280,40,inv)==(inv?0:255));
        CHECK(CalNative_Threshold(-32768,100,10,1280,40,inv)==(inv?255:0));
    }
    CHECK(NativeTriggerShift(20,40,30,512)==-1 && NativeTriggerShift(40,20,30,512)==-1);
    CHECK(!NativeTriggerShift(20,20,20,1024) && !NativeTriggerShift(20,40,50,1024));
    CHECK(!NativeTriggerShift(20,40,30,0));
    CHECK(NativePulseTime(100000000,-999)==100099999u);
    CHECK(NativePulseTime(100000000,0)==100000000u);
    CHECK(NativePulseTime(100000000,999)==99900199u);
    CHECK(NativePulseTime(UINT32_MAX,-999)==UINT32_MAX);
    CHECK(NativePulseTime(100000000,1000)==100000000u);
    /* Changing live ranges/coefficients/ADC offset cannot reinterpret HOLD,
     * or the other channel of an alternate acquisition. */
    _State.Value=HOLD;_A_Range=1;_1_posi=65;ADCoffset=54;Ka1[0]=-8;Ka2[0]=768;
    CHECK(Process_NativeAnalog(0).range==0 && Process_NativeOffset(0)==40 && Process_NativeYpos(0)==100);
    CHECK(CSVdata(0,0,0,150)==500000);
    _State.Value=RUN;_Tr_source=4;TrigSourceEnable=1;
    reads=0;BitMask=0xff00u;ReverseBitMask=~0xff00u;TransferFIFO(0,1);
    CHECK(Process_NativeAnalog(0).gain==1280 && Process_NativeAnalog(0).offset==40);
    CHECK(Process_NativeAnalog(1).gain==768 && Process_NativeAnalog(1).offset==54);
    puts("PASS Normal calibrated trace and OS endpoints, meter numerics, voltage CSV, trigger and PPM");
}

int main(void)
{
    unsigned i,first,last;ViewWindowGeometry v;
    _Mode=AUTO;_State.Value=RUN;_T_base=19;_1_source=1;_Tr_source=TRACK1;
    TempKp1=614;_X_posi.Value=0;Capture(4095,0);
    CHECK(NativeWindow_Count()==4095);CHECK(Process_NativeOverview(&first,&last));
    CHECK(NativeWindow_Geometry(386,&v));
    CHECK(v.capture_count==4096 && v.window_start_q16==60u*65536u);
    printf("Normal transfer: prefix=%u capacity=%u origin=60 shift=0 step=%u points=%u first=%u last=%u\n",NativeWindow_Count(),bag_max_buf,TempKp1,sent,first,last);
    /* All cells / one empty at the tail / a damaged viewport / damage beyond
     * it. No invalid cell or old suffix is counted as new valid history. */
    Capture(4096,0);CHECK(Process_NativeOverview(&first,&last));
    empty_at=1000;Capture(4096,0);CHECK(NativeWindow_Count()==1000 && Process_NativeOverview(&first,&last));
    CHECK(NativeWindow_Geometry(386,&v) && v.capture_count==4096);
    empty_at=100;Capture(4096,0);CHECK(NativeWindow_Count()==100 && !Process_NativeOverview(&first,&last));
    empty_at=UINT32_MAX;Capture(200,0);CHECK(!Process_NativeOverview(&first,&last));
    /* A partial prefix can cover the narrow panel but not a wider viewport. */
    TempKp1=1024;_T_base=16;Capture(320,0);MAX_X=311;
    CHECK(Process_NativeOverview(&first,&last));MAX_X=397;CHECK(!Process_NativeOverview(&first,&last));
    /* Old metadata is revoked synchronously at the first actual write. */
    Capture(4096,0);CHECK(Process_NativeOverview(&first,&last));
    reads=0;TransferFIFO(0,0);CHECK(NativeWindow_Count()==1 && !Process_NativeOverview(&first,&last));
    /* HOLD republishes the same complete record, without touching FIFO. */
    Capture(4096,-2);_State.Value=HOLD;reads=0;Test_NativeProcess(-2);
    CHECK(!reads && Process_NativeOverview(&first,&last));
    CHECK(NativeWindow_Geometry(386,&v) && v.window_start_q16==2u*65536u);
    for(i=0;i<8;++i){_X_posi.Value=(s16)(i*300);Test_NativeProcess(-2);CHECK(!reads && Process_NativeOverview(&first,&last));}
    _X_posi.Value=3900;Test_NativeProcess(0);CHECK(!Process_NativeOverview(&first,&last));
    _X_posi.Value=0;Test_NativeProcess(0);CHECK(Process_NativeOverview(&first,&last));
    /* Existing policy restrictions remain in the real Process predicates. */
    _Mode=SCAN;CHECK(!Process_NativeOverview(&first,&last));_Mode=X_Y;CHECK(!Process_NativeOverview(&first,&last));_Mode=AUTO;
    ShowFFT=1;CHECK(!Process_NativeOverview(&first,&last));ShowFFT=0;
    OSBuffer=OsBufferLogicFlag=1;CHECK(!Process_NativeOverview(&first,&last));OSBuffer=OsBufferLogicFlag=0;
    FlagFrameMode=1;CHECK(!Process_NativeOverview(&first,&last));FlagFrameMode=0;
    native_buffer_pending=1;CHECK(!Process_NativeOverview(&first,&last));BufferRestore=1;CHECK(Process_NativeOverview(&first,&last));
    /* A real RUN timebase reconfiguration cannot reinterpret an old capture.
     * HOLD and successful BUF restoration retain their immutable raw data. */
    _State.Value=HOLD;Test_NativeBaseMetadata();CHECK(Process_NativeOverview(&first,&last));
    _State.Value=2;Test_NativeBaseMetadata();CHECK(Process_NativeOverview(&first,&last));
    i=reads;_State.Value=RUN;Test_NativeBaseMetadata();
    CHECK(!Process_NativeOverview(&first,&last) && !NativeWindow_Count() && reads==i);
    _State.Value=HOLD;Test_NativeProcess(0);CHECK(!Process_NativeOverview(&first,&last));
    _State.Value=RUN;Capture(4096,0);CHECK(Process_NativeOverview(&first,&last));
    SupportedLifecycle();
    /* Publish raw rail warnings through the actual transfer + Process tail,
     * not a direct test-only call to the private publication helper. */
    _Mode=AUTO;_T_base=16;_Tr_source=0;FrameMode=FlagFrameMode=0;
    OsBufferLogicFlag=OSBuffer=0;_1_source=_2_source=1;
    Title[0][COUPLE].Value=Title[1][COUPLE].Value=0;
    native_buffer_pending=BufferRestore=0;_X_posi.Value=0;TempKp1=1024;
    _State.Value=RUN;rail_at=100;rail_word=0x0000ff00u;empty_at=UINT32_MAX;
    Capture(4096,0);CHECK(Process_NativeClip(0)==1 && Process_NativeClip(1)==2);
    _State.Value=HOLD;reads=0;Test_NativeProcess(0);
    CHECK(!reads && Process_NativeClip(0)==1 && Process_NativeClip(1)==2);
    InvertA=InvertB=1;CHECK(Process_NativeClip(0)==2 && Process_NativeClip(1)==1);
    InvertA=InvertB=0;_State.Value=RUN;empty_at=0;rail_at=100;
    Capture(4096,0);CHECK(Process_NativeClip(0)==1 && Process_NativeClip(1)==2);
    CHECK(NativeWindow_Count()==0); /* Warning does not declare the frame valid. */
    rail_at=empty_at=100;Capture(4096,0);
    CHECK(!Process_NativeClip(0) && !Process_NativeClip(1)); /* Invalid rail alone. */
    empty_at=UINT32_MAX;
    InvertA=InvertB=0;_State.Value=RUN;rail_at=UINT32_MAX;Capture(4096,0);
    CHECK(!Process_NativeClip(0) && !Process_NativeClip(1));

    ADCoffset=54;_State.Value=RUN;Capture(4096,0);
    CHECK(Process_NativeOffset(0)==54 && Process_NativeOffset(1)==54);
    _State.Value=HOLD;CalFlag=1;_A_Range=_B_Range=0;_1_source=_2_source=1;
    Ka2[0]=Kb2[0]=1024;attrs[0].SCALE=2000;LastA_Mid=LastB_Mid=80;
    {
        s32 csv_a=CSVdata(0,0,10,129),csv_b=CSVdata(1,0,10,130);
        s16 qa=QParam(0,10,1),qb=QParam(1,10,1);
        ADCoffset=0;
        CHECK(CSVdata(0,0,10,129)==csv_a && CSVdata(1,0,10,130)==csv_b);
        CHECK(QParam(0,10,1)==qa && QParam(1,10,1)==qb);
    }
    reads=0;Test_NativeProcess(0);
    CHECK(Process_NativeOffset(0)==54 && Process_NativeOffset(1)==54 && !reads);
    _State.Value=2;CHECK(Process_NativeOffset(0)==54);
    _State.Value=RUN;CHECK(Process_NativeOffset(0)==54);Capture(4096,0);
    _State.Value=HOLD;ADCoffset=54;CHECK(Process_NativeOffset(0)==0 && Process_NativeOffset(1)==0);
    CalibratedNormal();BatteryBoundary();
    printf("PASS Native overview transfer: %u checks; real transfer/selection/interpolation, prefix/viewport, HOLD/XPOS, policy; no hardware\n",checks);
    return 0;
}
