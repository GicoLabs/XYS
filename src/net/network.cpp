#include "xys/net/network.hpp"
#include "xys/memory/pmm.hpp"
extern "C" void* memset(void* destination,int value,unsigned long long count){auto* bytes=static_cast<unsigned char*>(destination);for(unsigned long long i=0;i<count;++i)bytes[i]=static_cast<unsigned char>(value);return destination;}
using u8=unsigned char;using u16=unsigned short;using u32=unsigned int;using u64=unsigned long long;
namespace xys::net {
namespace {
constexpr u16 pci_addr=0xCF8,pci_data=0xCFC;
constexpr u32 REG_CTRL=0x0000,REG_STATUS=0x0008,REG_ICR=0x00C0,REG_RAL=0x5400,REG_RAH=0x5404;
constexpr u32 REG_RCTL=0x0100,REG_TCTL=0x0400,REG_TIPG=0x0410;
constexpr u32 REG_RDBAL=0x2800,REG_RDBAH=0x2804,REG_RDLEN=0x2808,REG_RDH=0x2810,REG_RDT=0x2818;
constexpr u32 REG_TDBAL=0x3800,REG_TDBAH=0x3804,REG_TDLEN=0x3808,REG_TDH=0x3810,REG_TDT=0x3818;
constexpr u32 CTRL_RST=1u<<26,CTRL_SLU=1u<<6,STATUS_LU=1u<<1;
constexpr u32 RX_COUNT=16,TX_COUNT=8,BUFFER_SIZE=2048;
constexpr u64 MAP_LIMIT=16ull*1024*1024*1024;
struct RxDesc{u64 address;u16 length;u16 checksum;u8 status;u8 errors;u16 special;};
struct TxDesc{u64 address;u16 length;u8 cso;u8 command;u8 status;u8 css;u16 special;};
static_assert(sizeof(RxDesc)==16&&sizeof(TxDesc)==16);
AdapterInfo nic{};bool active=false;char state[64]="NOT INITIALIZED";
RxDesc* rx_ring=nullptr;TxDesc* tx_ring=nullptr;
u64 rx_ring_phys=0,tx_ring_phys=0,rx_buffers[RX_COUNT]{},tx_buffers[TX_COUNT]{};
u32 tx_index=0,rx_index=0,rx_seen=0,dhcp_server=0;u16 current_tcp_port=49152,current_dns_port=53000,current_dns_id=0x585A;u32 arp_cache_ip[8]{},arp_cache_count=0,arp_cache_next=0;u8 arp_cache_mac[8][6]{};char dns_cache_name[8][64]{};u32 dns_cache_ip[8]{},dns_cache_count=0,dns_cache_next=0;
void out32(u16 p,u32 v){__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p));}
u32 in32(u16 p){u32 v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p));return v;}
void serial(const char*s){while(s&&*s){if(*s=='\n'){const u8 c='\r';__asm__ volatile("outb %0,%1"::"a"(c),"Nd"(static_cast<u16>(0x3F8)));}const u8 c=static_cast<u8>(*s++);__asm__ volatile("outb %0,%1"::"a"(c),"Nd"(static_cast<u16>(0x3F8)));}}
void hex64(u64 v){static constexpr char d[]="0123456789ABCDEF";for(int n=60;n>=0;n-=4){const char c[2]={d[(v>>n)&15],0};serial(c);}}
void hex8(u8 v){static constexpr char d[]="0123456789ABCDEF";const char s[3]={d[v>>4],d[v&15],0};serial(s);}
u32 read_cfg(u8 b,u8 d,u8 f,u8 o){out32(pci_addr,0x80000000u|(static_cast<u32>(b)<<16)|(static_cast<u32>(d)<<11)|(static_cast<u32>(f)<<8)|(o&0xFC));return in32(pci_data);}
void write_cfg(u8 b,u8 d,u8 f,u8 o,u32 v){out32(pci_addr,0x80000000u|(static_cast<u32>(b)<<16)|(static_cast<u32>(d)<<11)|(static_cast<u32>(f)<<8)|(o&0xFC));out32(pci_data,v);}
u32 reg_read(u32 o){return *reinterpret_cast<volatile u32*>(nic.mmio_base+o);}
void reg_write(u32 o,u32 v){*reinterpret_cast<volatile u32*>(nic.mmio_base+o)=v;}
void copy_bytes(u8*d,const u8*s,u32 n){for(u32 i=0;i<n;++i)d[i]=s[i];}
void zero_bytes(u8*d,u32 n){for(u32 i=0;i<n;++i)d[i]=0;}
void put16(u8*p,u16 v){p[0]=static_cast<u8>(v>>8);p[1]=static_cast<u8>(v);}
void put32(u8*p,u32 v){p[0]=static_cast<u8>(v>>24);p[1]=static_cast<u8>(v>>16);p[2]=static_cast<u8>(v>>8);p[3]=static_cast<u8>(v);}
u16 get16(const u8*p){return static_cast<u16>((static_cast<u16>(p[0])<<8)|p[1]);}
u32 get32(const u8*p){return (static_cast<u32>(p[0])<<24)|(static_cast<u32>(p[1])<<16)|(static_cast<u32>(p[2])<<8)|p[3];}
void print_ip(u32 ip){hex8(static_cast<u8>(ip>>24));serial(".");hex8(static_cast<u8>(ip>>16));serial(".");hex8(static_cast<u8>(ip>>8));serial(".");hex8(static_cast<u8>(ip));}
u16 checksum(const u8*p,u32 n){u32 sum=0;for(u32 i=0;i+1<n;i+=2)sum+=(static_cast<u32>(p[i])<<8)|p[i+1];if(n&1)sum+=static_cast<u32>(p[n-1])<<8;while(sum>>16)sum=(sum&0xFFFF)+(sum>>16);return static_cast<u16>(~sum);}
void set_state(const char*s){u32 i=0;while(s[i]&&i<sizeof(state)-1){state[i]=s[i];++i;}state[i]=0;}
bool find_nic(){
 for(u32 b=0;b<256;++b){for(u32 d=0;d<32;++d){const u32 first=read_cfg(static_cast<u8>(b),static_cast<u8>(d),0,0);if(static_cast<u16>(first)==0xFFFF)continue;
  const u32 hdr=read_cfg(static_cast<u8>(b),static_cast<u8>(d),0,0x0C);const u32 funcs=((hdr>>23)&1u)?8u:1u;
  for(u32 f=0;f<funcs;++f){const u32 id=read_cfg(static_cast<u8>(b),static_cast<u8>(d),static_cast<u8>(f),0);const u16 vendor=static_cast<u16>(id),device=static_cast<u16>(id>>16);
   if(vendor!=0x8086||device!=0x100E)continue;const u32 cls=read_cfg(static_cast<u8>(b),static_cast<u8>(d),static_cast<u8>(f),8);
   if(static_cast<u8>(cls>>24)!=2||static_cast<u8>(cls>>16)!=0)continue;const u32 bar=read_cfg(static_cast<u8>(b),static_cast<u8>(d),static_cast<u8>(f),0x10);if(bar&1u)continue;
   u64 base=bar&~0xFULL;if(((bar>>1)&3u)==2u)base|=static_cast<u64>(read_cfg(static_cast<u8>(b),static_cast<u8>(d),static_cast<u8>(f),0x14))<<32;
   if(!base||base>=MAP_LIMIT)continue;nic.vendor_id=vendor;nic.device_id=device;nic.bus=static_cast<u8>(b);nic.device=static_cast<u8>(d);nic.function=static_cast<u8>(f);nic.mmio_base=base;
   const u32 cmd=read_cfg(nic.bus,nic.device,nic.function,4);write_cfg(nic.bus,nic.device,nic.function,4,(cmd&0xFFFFu)|6u);return true;
  }
 }}
 return false;
}
bool allocate_rings(){
 rx_ring_phys=xys::memory::allocate_frame();tx_ring_phys=xys::memory::allocate_frame();
 if(!rx_ring_phys||!tx_ring_phys)return false;
 rx_ring=reinterpret_cast<RxDesc*>(rx_ring_phys);tx_ring=reinterpret_cast<TxDesc*>(tx_ring_phys);
 zero_bytes(reinterpret_cast<u8*>(rx_ring),4096);zero_bytes(reinterpret_cast<u8*>(tx_ring),4096);
 for(u32 i=0;i<RX_COUNT;++i){rx_buffers[i]=xys::memory::allocate_frame();if(!rx_buffers[i])return false;zero_bytes(reinterpret_cast<u8*>(rx_buffers[i]),4096);rx_ring[i]={rx_buffers[i],0,0,0,0,0};}
 for(u32 i=0;i<TX_COUNT;++i){tx_buffers[i]=xys::memory::allocate_frame();if(!tx_buffers[i])return false;zero_bytes(reinterpret_cast<u8*>(tx_buffers[i]),4096);tx_ring[i]={tx_buffers[i],0,0,0,1,0,0};}
 return true;
}
bool init_queues(){
 if(!allocate_rings())return false;
 reg_write(REG_RCTL,0);reg_write(REG_TCTL,0);
 reg_write(REG_RDBAL,static_cast<u32>(rx_ring_phys));reg_write(REG_RDBAH,static_cast<u32>(rx_ring_phys>>32));
 reg_write(REG_RDLEN,RX_COUNT*sizeof(RxDesc));reg_write(REG_RDH,0);reg_write(REG_RDT,RX_COUNT-1);
 reg_write(REG_TDBAL,static_cast<u32>(tx_ring_phys));reg_write(REG_TDBAH,static_cast<u32>(tx_ring_phys>>32));
 reg_write(REG_TDLEN,TX_COUNT*sizeof(TxDesc));reg_write(REG_TDH,0);reg_write(REG_TDT,0);
 reg_write(REG_TIPG,0x0060200Au);
 reg_write(REG_TCTL,0x0004010Au);
 reg_write(REG_RCTL,0x04008002u);
 return true;
}
bool transmit(const u8*data,u16 length){
 if(!data||length<14||length>BUFFER_SIZE)return false;
 TxDesc&d=tx_ring[tx_index];if((d.status&1u)==0)return false;
 copy_bytes(reinterpret_cast<u8*>(tx_buffers[tx_index]),data,length);
 d.length=length;d.cso=0;d.command=0x0B;d.status=0;d.css=0;d.special=0;
 const u32 slot=tx_index;tx_index=(tx_index+1)%TX_COUNT;reg_write(REG_TDT,tx_index);
 for(u32 wait=0;wait<2000000;++wait)if(tx_ring[slot].status&1u)return true;
 return false;
}
bool receive_dhcp_reply(u8 expected_type){
 for(u32 n=0;n<RX_COUNT;++n){RxDesc&d=rx_ring[rx_index];if((d.status&1u)==0)break;
  const u16 len=d.length;const u8*frame=reinterpret_cast<const u8*>(rx_buffers[rx_index]);++rx_seen;
  bool matched=false;
  if(len>=14+20+8+240&&get16(frame+12)==0x0800&&frame[23]==17){
   const u32 ihl=(frame[14]&15u)*4u;const u8*udp=frame+14+ihl;
   const u16 udp_length=get16(udp+4);
   if(get16(udp)==67&&get16(udp+2)==68&&udp_length>=8+240&&14+ihl+udp_length<=len){
    const u8*bootp=udp+8;const u32 bootp_length=udp_length-8;
    if(bootp[0]==2&&get32(bootp+4)==0x58595331&&bootp[236]==99&&bootp[237]==130&&bootp[238]==83&&bootp[239]==99){
     const u32 yiaddr=get32(bootp+16);u32 p=240;u8 message=0;
     while(p<bootp_length){const u8 type=bootp[p++];if(type==255)break;if(type==0)continue;if(p>=bootp_length)break;const u8 size=bootp[p++];if(p+size>bootp_length)break;
      if(type==53&&size==1)message=bootp[p];
      else if(type==54&&size==4)dhcp_server=get32(bootp+p);
      else if(expected_type==5&&type==1&&size==4)nic.subnet_mask=get32(bootp+p);
      else if(expected_type==5&&type==3&&size>=4)nic.gateway=get32(bootp+p);
      else if(expected_type==5&&type==6&&size>=4)nic.dns_server=get32(bootp+p);
      p+=size;
     }
     if(message==expected_type){
      matched=true;
      if(expected_type==2)nic.ipv4_address=yiaddr;
      if(expected_type==5)nic.ipv4_address=yiaddr?yiaddr:nic.ipv4_address;
     }
    }
   }
  }
  d.status=0;d.length=0;d.errors=0;reg_write(REG_RDT,rx_index);rx_index=(rx_index+1)%RX_COUNT;
  if(matched)return true;
 }
 return false;
}
bool send_dhcp_message(u8 message_type){
 u8 packet[320]{};u32 p=0;
 for(u32 i=0;i<6;++i)packet[p++]=0xFF;copy_bytes(packet+p,nic.mac,6);p+=6;put16(packet+p,0x0800);p+=2;
 const u32 ip=p;packet[p++]=0x45;packet[p++]=0;const u32 ip_length_offset=p;p+=2;put16(packet+p,0x5859);p+=2;put16(packet+p,0x4000);p+=2;packet[p++]=64;packet[p++]=17;put16(packet+p,0);p+=2;
 p+=4;p+=4;put32(packet+ip+16,0xFFFFFFFFu);put16(packet+ip+10,checksum(packet+ip,20));
 const u32 udp=p;put16(packet+p,68);p+=2;put16(packet+p,67);p+=2;const u32 udp_length_offset=p;p+=2;put16(packet+p,0);p+=2;
 packet[p++]=1;packet[p++]=1;packet[p++]=6;packet[p++]=0;put32(packet+p,0x58595331);p+=4;put16(packet+p,0);p+=2;put16(packet+p,0x8000);p+=2;p+=16;
 copy_bytes(packet+p,nic.mac,6);p+=6;p+=10;p+=64;p+=128;
 packet[p++]=99;packet[p++]=130;packet[p++]=83;packet[p++]=99;
 packet[p++]=53;packet[p++]=1;packet[p++]=message_type;
 if(message_type==3){
  packet[p++]=50;packet[p++]=4;put32(packet+p,nic.ipv4_address);p+=4;
  packet[p++]=54;packet[p++]=4;put32(packet+p,dhcp_server);p+=4;
 }
 packet[p++]=55;packet[p++]=4;packet[p++]=1;packet[p++]=3;packet[p++]=6;packet[p++]=51;
 packet[p++]=255;
 const u32 bootp_length=p-(udp+8);const u32 udp_length=8+bootp_length;const u32 ip_length=20+udp_length;
 put16(packet+ip_length_offset,static_cast<u16>(ip_length));put16(packet+udp_length_offset,static_cast<u16>(udp_length));
 put16(packet+ip+10,0);put16(packet+ip+10,checksum(packet+ip,20));
 const u32 frame_length=p;
 if(frame_length<60)for(u32 i=frame_length;i<60;++i)packet[i]=0;
 return transmit(packet,static_cast<u16>(frame_length<60?60:frame_length));
}
u8 rx_scratch[BUFFER_SIZE]{};
bool next_frame(u16& length){
 RxDesc&d=rx_ring[rx_index];if((d.status&1u)==0)return false;
 length=d.length;if(length>BUFFER_SIZE)length=0;
 if(length)copy_bytes(rx_scratch,reinterpret_cast<const u8*>(rx_buffers[rx_index]),length);
 d.status=0;d.length=0;d.errors=0;reg_write(REG_RDT,rx_index);rx_index=(rx_index+1)%RX_COUNT;
 return length!=0;
}
bool arp_resolve(u32 target_ip,u8* target_mac){
 for(u32 i=0;i<arp_cache_count;++i)if(arp_cache_ip[i]==target_ip){copy_bytes(target_mac,arp_cache_mac[i],6);return true;}
 u8 packet[60]{};for(u32 i=0;i<6;++i)packet[i]=0xFF;copy_bytes(packet+6,nic.mac,6);put16(packet+12,0x0806);
 put16(packet+14,1);put16(packet+16,0x0800);packet[18]=6;packet[19]=4;put16(packet+20,1);
 copy_bytes(packet+22,nic.mac,6);put32(packet+28,nic.ipv4_address);put32(packet+38,target_ip);
 if(!transmit(packet,60))return false;
 for(u32 wait=0;wait<300000000;++wait){u16 length=0;if(!next_frame(length))continue;
  if(length>=42&&get16(rx_scratch+12)==0x0806&&get16(rx_scratch+20)==2&&
     get32(rx_scratch+28)==target_ip&&get32(rx_scratch+38)==nic.ipv4_address){
   copy_bytes(target_mac,rx_scratch+22,6);const u32 slot=arp_cache_next;arp_cache_ip[slot]=target_ip;copy_bytes(arp_cache_mac[slot],target_mac,6);arp_cache_next=(arp_cache_next+1)%8;if(arp_cache_count<8)++arp_cache_count;return true;
  }
 }
 return false;
}
bool dns_resolve_host(const char* hostname,u32 dns_ip,u32& answer_ip){
 for(u32 i=0;i<dns_cache_count;++i){u32 j=0;while(hostname[j]&&dns_cache_name[i][j]&&hostname[j]==dns_cache_name[i][j])++j;if(!hostname[j]&&!dns_cache_name[i][j]){answer_ip=dns_cache_ip[i];return true;}}
 current_dns_port=static_cast<u16>(current_dns_port+1);if(current_dns_port<53000)current_dns_port=53000;++current_dns_id;
 u8 server_mac[6]{};if(!arp_resolve(dns_ip,server_mac)){set_state("DNS ARP RESOLUTION FAILED");serial("XYS NET: DNS ARP FAILED\n");return false;}
 u8 packet[512]{};u32 p=0;copy_bytes(packet,server_mac,6);copy_bytes(packet+6,nic.mac,6);p=12;put16(packet+p,0x0800);p+=2;
 const u32 ip=p;packet[p++]=0x45;packet[p++]=0;const u32 iplen_pos=p;p+=2;put16(packet+p,0x585A);p+=2;put16(packet+p,0x4000);p+=2;packet[p++]=64;packet[p++]=17;put16(packet+p,0);p+=2;
 put32(packet+p,nic.ipv4_address);p+=4;put32(packet+p,dns_ip);p+=4;
 put16(packet+p,current_dns_port);p+=2;put16(packet+p,53);p+=2;const u32 udplen_pos=p;p+=2;put16(packet+p,0);p+=2;
 const u32 dns=p;put16(packet+p,current_dns_id);p+=2;put16(packet+p,0x0100);p+=2;put16(packet+p,1);p+=2;put16(packet+p,0);p+=2;put16(packet+p,0);p+=2;put16(packet+p,0);p+=2;
 const char* label=hostname;if(!label||!*label)return false;
 while(*label){const char* end=label;u32 n=0;while(end[n]&&end[n]!='.')++n;if(!n||n>63)return false;packet[p++]=static_cast<u8>(n);for(u32 c=0;c<n;++c)packet[p++]=static_cast<u8>(label[c]);label+=n;if(*label=='.')++label;else if(*label)return false;}
 packet[p++]=0;put16(packet+p,1);p+=2;put16(packet+p,1);p+=2;
 const u32 dns_length=p-dns,udp_length=8+dns_length,ip_length=20+udp_length;
 put16(packet+udplen_pos,static_cast<u16>(udp_length));put16(packet+iplen_pos,static_cast<u16>(ip_length));put16(packet+ip+10,checksum(packet+ip,20));
 if(!transmit(packet,static_cast<u16>(p))){set_state("DNS QUERY TRANSMIT FAILED");serial("XYS NET: DNS TX FAILED\n");return false;}
 for(u32 wait=0;wait<300000000;++wait){u16 length=0;if(!next_frame(length))continue;
  if(length<14+20+8+12||get16(rx_scratch+12)!=0x0800)continue;
  const u32 ihl=(rx_scratch[14]&15u)*4u;const u8*udp_header=rx_scratch+14+ihl;
  if(rx_scratch[23]==17&&get16(udp_header)==53&&get16(udp_header+2)==current_dns_port){
    const u8*msg=udp_header+8;const u32 msglen=get16(udp_header+4)-8;
    if(msglen>=12&&get16(msg)==current_dns_id&&(get16(msg+2)&0x8000)&&get16(msg+6)>0){
     u32 off=12;while(off<msglen&&msg[off]){const u8 n=msg[off++];if((n&0xC0)==0xC0){off++;break;}if(off+n>msglen)return false;off+=n;}
     if(off>=msglen)return false;++off;if(off+4>msglen)return false;off+=4;
     const u16 answers=get16(msg+6);
     for(u32 a=0;a<answers&&off+12<=msglen;++a){
      if((msg[off]&0xC0)==0xC0)off+=2;
      else{while(off<msglen&&msg[off]){const u8 n=msg[off++];if(off+n>msglen)return false;off+=n;}++off;}
      if(off+10>msglen)return false;const u16 type=get16(msg+off),klass=get16(msg+off+2),rdlen=get16(msg+off+8);off+=10;
      if(off+rdlen>msglen)return false;
      if(type==1&&klass==1&&rdlen==4){answer_ip=get32(msg+off);const u32 slot=dns_cache_next;u32 n=0;while(hostname[n]&&n<63){dns_cache_name[slot][n]=hostname[n];++n;}dns_cache_name[slot][n]=0;dns_cache_ip[slot]=answer_ip;dns_cache_next=(dns_cache_next+1)%8;if(dns_cache_count<8)++dns_cache_count;return true;}
      off+=rdlen;
     }
    }
   }
  }
 set_state("DNS RESPONSE TIMEOUT");serial("XYS NET: DNS RESPONSE TIMEOUT\n");return false;
}
u16 tcp_checksum(u32 source,u32 destination,const u8*segment,u32 length){
 u32 sum=0;sum+=(source>>16)&0xFFFF;sum+=source&0xFFFF;sum+=(destination>>16)&0xFFFF;sum+=destination&0xFFFF;sum+=6;sum+=length;
 for(u32 i=0;i+1<length;i+=2)sum+=(static_cast<u32>(segment[i])<<8)|segment[i+1];
 if(length&1)sum+=static_cast<u32>(segment[length-1])<<8;
 while(sum>>16)sum=(sum&0xFFFF)+(sum>>16);
 return static_cast<u16>(~sum);
}
bool send_tcp_segment(const u8*destination_mac,u32 destination_ip,u32 sequence,u32 acknowledgement,u8 flags,const u8*payload,u16 payload_length){
 u8 packet[512]{};u32 p=0;copy_bytes(packet,destination_mac,6);copy_bytes(packet+6,nic.mac,6);p=12;put16(packet+p,0x0800);p+=2;
 const u32 ip=p;packet[p++]=0x45;packet[p++]=0;const u32 iplen_pos=p;p+=2;put16(packet+p,0x585B);p+=2;put16(packet+p,0x4000);p+=2;packet[p++]=64;packet[p++]=6;put16(packet+p,0);p+=2;
 put32(packet+p,nic.ipv4_address);p+=4;put32(packet+p,destination_ip);p+=4;
 const u32 tcp=p;put16(packet+p,current_tcp_port);p+=2;put16(packet+p,80);p+=2;put32(packet+p,sequence);p+=4;put32(packet+p,acknowledgement);p+=4;packet[p++]=0x50;packet[p++]=flags;put16(packet+p,64240);p+=2;put16(packet+p,0);p+=2;put16(packet+p,0);p+=2;
 for(u32 i=0;i<payload_length;++i)packet[p++]=payload[i];
 const u32 tcp_length=20+payload_length,ip_length=20+tcp_length;
 put16(packet+iplen_pos,static_cast<u16>(ip_length));put16(packet+tcp+16,tcp_checksum(nic.ipv4_address,destination_ip,packet+tcp,tcp_length));put16(packet+ip+10,checksum(packet+ip,20));
 return transmit(packet,static_cast<u16>(p));
}
bool append_text(u8* destination,u32& length,u32 capacity,const char* source){
 while(*source){if(length>=capacity)return false;destination[length++]=static_cast<u8>(*source++);}return true;
}
constexpr u32 HTTP_RX_CAPACITY=8192;
u8 http_rx_buffer[HTTP_RX_CAPACITY]{};
char ascii_lower(char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;}
bool header_name_is(const u8*line,u32 length,const char*name){
 u32 i=0;while(name[i]&&i<length&&ascii_lower(static_cast<char>(line[i]))==ascii_lower(name[i]))++i;
 return !name[i]&&i<length&&line[i]==':';
}
bool parse_http_response(u32 received,char*output,u32 capacity,u32&output_length,u16&status_code,u32&expected_body,bool&chunked){
 output_length=0;status_code=0;expected_body=0xFFFFFFFFu;chunked=false;
 u32 header_end=0;for(u32 i=0;i+3<received;++i)if(http_rx_buffer[i]==13&&http_rx_buffer[i+1]==10&&http_rx_buffer[i+2]==13&&http_rx_buffer[i+3]==10){header_end=i+4;break;}
 if(!header_end)return false;
 u32 line_end=0;while(line_end+1<header_end&&!(http_rx_buffer[line_end]==13&&http_rx_buffer[line_end+1]==10))++line_end;
 if(line_end<12||http_rx_buffer[0]!='H'||http_rx_buffer[1]!='T'||http_rx_buffer[2]!='T'||http_rx_buffer[3]!='P'||http_rx_buffer[4]!='/')return false;
 u32 code_pos=0;while(code_pos<line_end&&http_rx_buffer[code_pos]!=' ')++code_pos;
 if(code_pos+3>=line_end)return false;
 status_code=static_cast<u16>((http_rx_buffer[code_pos+1]-'0')*100+(http_rx_buffer[code_pos+2]-'0')*10+(http_rx_buffer[code_pos+3]-'0'));
 u32 cursor=line_end+2;
 while(cursor+1<header_end){
  u32 end=cursor;while(end+1<header_end&&!(http_rx_buffer[end]==13&&http_rx_buffer[end+1]==10))++end;
  if(end==cursor)break;
  const u8*line=http_rx_buffer+cursor;const u32 line_length=end-cursor;
  if(header_name_is(line,line_length,"content-length")){
   u32 p=14,value=0;bool any=false;while(p<line_length&&(line[p]==' '||line[p]=='\t'))++p;
   while(p<line_length&&line[p]>='0'&&line[p]<='9'){any=true;const u32 digit=line[p++]-'0';if(value>(0xFFFFFFFFu-digit)/10)return false;value=value*10+digit;}
   if(any)expected_body=value;
  }else if(header_name_is(line,line_length,"transfer-encoding")){
   for(u32 p=0;p+7<line_length;++p){static constexpr char token[]="chunked";u32 n=0;while(n<7&&p+n<line_length&&ascii_lower(static_cast<char>(line[p+n]))==token[n])++n;if(n==7)chunked=true;}
  }
  cursor=end+2;
 }
 static constexpr char chunk_token[]="chunked";
 for(u32 i=0;i+7<=header_end;++i){u32 n=0;while(n<7&&ascii_lower(static_cast<char>(http_rx_buffer[i+n]))==chunk_token[n])++n;if(n==7)chunked=true;}
 if(!chunked&&received>=header_end+7&&received>=5&&http_rx_buffer[received-5]=='0'&&http_rx_buffer[received-4]=='\r'&&http_rx_buffer[received-3]=='\n'&&http_rx_buffer[received-2]=='\r'&&http_rx_buffer[received-1]=='\n'){
  u32 end=header_end;bool hex=true;while(end+1<received&&!(http_rx_buffer[end]=='\r'&&http_rx_buffer[end+1]=='\n')){const char c=ascii_lower(static_cast<char>(http_rx_buffer[end]));if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))hex=false;++end;}if(hex&&end>header_end)chunked=true;
 }
 const u32 body_available=received-header_end;
 if(!chunked){
  u32 count=body_available;if(expected_body!=0xFFFFFFFFu&&count>expected_body)count=expected_body;
  if(count>=capacity)count=capacity-1;
  for(u32 i=0;i<count;++i)output[i]=static_cast<char>(http_rx_buffer[header_end+i]);
  output[count]=0;output_length=count;return true;
 }
 u32 input=header_end,produced=0;
 while(input+2<=received){
  u32 chunk=0;bool digits=false;
  while(input<received&&http_rx_buffer[input]!='\r'&&http_rx_buffer[input]!=';'){
   const u8 c=http_rx_buffer[input++];u32 value;
   if(c>='0'&&c<='9')value=c-'0';else if(ascii_lower(c)>='a'&&ascii_lower(c)<='f')value=ascii_lower(c)-'a'+10;else return false;
   if(chunk>(0xFFFFFFFFu-value)/16)return false;chunk=chunk*16+value;digits=true;
  }
  if(!digits)return false;
  while(input<received&&http_rx_buffer[input]!='\r')++input;
  if(input+1>=received)return false;input+=2;
  if(chunk==0){output[produced]=0;output_length=produced;return true;}
  if(input+chunk+2>received)return false;
  u32 copy=chunk;if(copy>=capacity-produced)copy=capacity-produced-1;
  for(u32 i=0;i<copy;++i)output[produced++]=static_cast<char>(http_rx_buffer[input+i]);
  input+=chunk;if(http_rx_buffer[input]!='\r'||http_rx_buffer[input+1]!='\n')return false;input+=2;
 }
 return false;
}
bool tcp_http_fetch(u32 destination_ip,const char* host,const char* path,char* output,u32 capacity,u32& output_length,u16& status_code){
 output_length=0;status_code=0;if(!host||!path||!output||capacity<2)return false;output[0]=0;
 current_tcp_port=static_cast<u16>(current_tcp_port+1);if(current_tcp_port<49152)current_tcp_port=49152;
 const u32 next_hop=((destination_ip&nic.subnet_mask)==(nic.ipv4_address&nic.subnet_mask))?destination_ip:nic.gateway;
 u8 peer_mac[6]{};if(!arp_resolve(next_hop,peer_mac))return false;
 u32 client_seq=0x58595301u,server_next=0;
 if(!send_tcp_segment(peer_mac,destination_ip,client_seq,0,0x02,nullptr,0))return false;
 bool connected=false;
 for(u32 wait=0;wait<300000000;++wait){
  u16 length=0;if(!next_frame(length))continue;
  if(length<54||get16(rx_scratch+12)!=0x0800||rx_scratch[23]!=6||get32(rx_scratch+26)!=destination_ip)continue;
  const u32 ihl=(rx_scratch[14]&15u)*4u;if(ihl<20||14+ihl+20>length)continue;
  const u8*tcp=rx_scratch+14+ihl;const u32 thl=(tcp[12]>>4)*4u;
  if(thl<20||get16(tcp)!=80||get16(tcp+2)!=current_tcp_port||14+ihl+thl>length)continue;
  if((tcp[13]&0x12)==0x12&&get32(tcp+8)==client_seq+1){server_next=get32(tcp+4)+1;connected=true;break;}
 }
 if(!connected){set_state("TCP SYN TIMEOUT");return false;}
 ++client_seq;
 if(!send_tcp_segment(peer_mac,destination_ip,client_seq,server_next,0x10,nullptr,0))return false;
 u8 request[256]{};u32 request_length=0;
 if(!append_text(request,request_length,sizeof(request)-1,"GET ")||
    !append_text(request,request_length,sizeof(request)-1,path)||
    !append_text(request,request_length,sizeof(request)-1," HTTP/1.1\r\nHost: ")||
    !append_text(request,request_length,sizeof(request)-1,host)||
    !append_text(request,request_length,sizeof(request)-1,"\r\nUser-Agent: XYS-BROWZER/0.2\r\nAccept: text/html,text/plain,*/*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n"))return false;
 if(!send_tcp_segment(peer_mac,destination_ip,client_seq,server_next,0x18,request,static_cast<u16>(request_length)))return false;
 client_seq+=request_length;
 u32 received=0;bool peer_closed=false;
 for(u32 wait=0;wait<300000000;++wait){
  u16 length=0;if(!next_frame(length))continue;
  if(length<54||get16(rx_scratch+12)!=0x0800||rx_scratch[23]!=6||get32(rx_scratch+26)!=destination_ip)continue;
  const u32 ip_total=get16(rx_scratch+16),ihl=(rx_scratch[14]&15u)*4u;
  if(ihl<20||ip_total<ihl+20||ip_total>length-14||14+ihl+20>length)continue;
  if((get16(rx_scratch+20)&0x3FFFu)!=0)continue;
  if(checksum(rx_scratch+14,ihl)!=0)continue;
  const u8*tcp=rx_scratch+14+ihl;const u32 thl=(tcp[12]>>4)*4u;
  if(thl<20||thl>ip_total-ihl||get16(tcp)!=80||get16(tcp+2)!=current_tcp_port||14+ihl+thl>length)continue;
  const u32 segment_length=ip_total-ihl;
  if(tcp_checksum(get32(rx_scratch+26),get32(rx_scratch+30),tcp,segment_length)!=0)continue;
  const u32 sequence=get32(tcp+4);const u8 flags=tcp[13];
  if(!(flags&0x10))continue;
  const u32 payload_length=ip_total-ihl-thl;const u8*payload=tcp+thl;
  if(sequence!=server_next){(void)send_tcp_segment(peer_mac,destination_ip,client_seq,server_next,0x10,nullptr,0);continue;}
  if(payload_length){
   u32 copy=payload_length;if(copy>HTTP_RX_CAPACITY-received)copy=HTTP_RX_CAPACITY-received;
   for(u32 i=0;i<copy;++i)http_rx_buffer[received+i]=payload[i];
   received+=copy;server_next+=payload_length;
   (void)send_tcp_segment(peer_mac,destination_ip,client_seq,server_next,0x10,nullptr,0);
  }
  if(flags&0x01){++server_next;peer_closed=true;(void)send_tcp_segment(peer_mac,destination_ip,client_seq,server_next,0x10,nullptr,0);break;}
  u32 header_end=0;for(u32 i=0;i+3<received;++i)if(http_rx_buffer[i]==13&&http_rx_buffer[i+1]==10&&http_rx_buffer[i+2]==13&&http_rx_buffer[i+3]==10){header_end=i+4;break;}
  if(header_end){
   u32 expected=0xFFFFFFFFu;bool chunked=false;char scratch[2]{};u32 ignored=0;u16 ignored_status=0;
   if(parse_http_response(received,scratch,sizeof(scratch),ignored,ignored_status,expected,chunked)&&!chunked&&expected!=0xFFFFFFFFu&&received-header_end>=expected){peer_closed=true;break;}
  }
  if(received==HTTP_RX_CAPACITY){peer_closed=true;break;}
 }
 if(!received)return false;
 u32 expected=0;bool chunked=false;
 if(!parse_http_response(received,output,capacity,output_length,status_code,expected,chunked)){
  set_state(peer_closed?"HTTP RESPONSE INCOMPLETE":"HTTP RESPONSE TIMEOUT");return false;
 }
 (void)peer_closed;
 return true;
}
bool start_e1000(){
 reg_write(REG_CTRL,reg_read(REG_CTRL)|CTRL_RST);bool reset=false;
 for(u32 n=0;n<1000000;++n)if((reg_read(REG_CTRL)&CTRL_RST)==0){reset=true;break;}
 if(!reset)return false;reg_write(REG_ICR,0xFFFFFFFFu);
 const u32 low=reg_read(REG_RAL),high=reg_read(REG_RAH);if((high&0x80000000u)==0)return false;
 nic.mac[0]=static_cast<u8>(low);nic.mac[1]=static_cast<u8>(low>>8);nic.mac[2]=static_cast<u8>(low>>16);nic.mac[3]=static_cast<u8>(low>>24);nic.mac[4]=static_cast<u8>(high);nic.mac[5]=static_cast<u8>(high>>8);
 reg_write(REG_CTRL,reg_read(REG_CTRL)|CTRL_SLU);nic.link_up=(reg_read(REG_STATUS)&STATUS_LU)!=0;
 return (nic.mac[0]|nic.mac[1]|nic.mac[2]|nic.mac[3]|nic.mac[4]|nic.mac[5])!=0;
}
}
bool initialize(){
 active=false;nic={};tx_index=rx_index=rx_seen=0;arp_cache_count=arp_cache_next=0;dns_cache_count=dns_cache_next=0;current_tcp_port=49152;current_dns_port=53000;current_dns_id=0x585A;
 if(!find_nic()){set_state("NO SUPPORTED ETHERNET ADAPTER");serial("XYS NET: NO SUPPORTED ETHERNET ADAPTER\n");return false;}
 serial("XYS NET: INTEL 82540EM PCI DEVICE FOUND, BAR0=");hex64(nic.mmio_base);serial("\n");
 if(!start_e1000()){set_state("E1000 INITIALIZATION FAILED");serial("XYS NET: E1000 INIT FAILED\n");return false;}
 serial("XYS NET: MAC ");for(u32 i=0;i<6;++i){hex8(nic.mac[i]);if(i!=5)serial(":");}serial(nic.link_up?" / LINK UP\n":" / LINK DOWN\n");
 if(!init_queues()){set_state("E1000 DMA RING ALLOCATION FAILED");serial("XYS NET: DMA RING ALLOCATION FAILED\n");return false;}
 serial("XYS NET: TX/RX DMA RINGS ONLINE\n");
 if(!send_dhcp_message(1)){set_state("E1000 TX QUEUE FAILED");serial("XYS NET: DHCP DISCOVER TRANSMIT FAILED\n");return false;}
 serial("XYS NET: DHCP DISCOVER SENT / WAITING FOR OFFER\n");
 bool offer=false;for(u32 wait=0;wait<300000000;++wait){if(receive_dhcp_reply(2)){offer=true;break;}}
 serial("XYS NET: RX DESCRIPTORS ");hex64(rx_seen);serial(" / RDH ");hex64(reg_read(REG_RDH));serial(" / TDH ");hex64(reg_read(REG_TDH));serial("\n");
 if(!offer){set_state("E1000 LINK UP / DHCP OFFER TIMEOUT");serial("XYS NET: DHCP OFFER NOT OBSERVED\n");active=true;return true;}
 serial("XYS NET: DHCP OFFER ");print_ip(nic.ipv4_address);serial(" / SERVER ");print_ip(dhcp_server);serial("\n");
 if(!send_dhcp_message(3)){set_state("DHCP REQUEST TRANSMIT FAILED");serial("XYS NET: DHCP REQUEST TRANSMIT FAILED\n");active=true;return true;}
 serial("XYS NET: DHCP REQUEST SENT / WAITING FOR ACK\n");
 bool acknowledged=false;for(u32 wait=0;wait<300000000;++wait){if(receive_dhcp_reply(5)){acknowledged=true;break;}}
 active=true;
 if(acknowledged){set_state("E1000 READY / DHCP LEASE ACTIVE");serial("XYS NET: DHCP ACK / ADDRESS ");print_ip(nic.ipv4_address);serial("\nXYS NET: MASK ");print_ip(nic.subnet_mask);serial(" / GATEWAY ");print_ip(nic.gateway);serial(" / DNS ");print_ip(nic.dns_server);serial("\n");u32 resolved=0;if(dns_resolve_host("example.com",nic.dns_server,resolved)){serial("XYS NET: DNS example.com -> ");print_ip(resolved);serial("\n");set_state("NETWORK ONLINE / DHCP + DNS READY");char test_body[128]{};u32 test_length=0;u16 test_status=0;if(tcp_http_fetch(resolved,"example.com","/",test_body,sizeof(test_body),test_length,test_status)){serial("XYS NET: HTTP RESPONSE ");hex64(test_status);serial(" / BODY BYTES ");hex64(test_length);serial("\nXYS NET: TCP + HTTP TEST PASSED\n");set_state("NETWORK ONLINE / HTTP READY");}else{serial("XYS NET: TCP/HTTP TEST FAILED\n");}}else{serial("XYS NET: DNS QUERY FAILED\n");}}
 else{set_state("E1000 LINK UP / DHCP ACK TIMEOUT");serial("XYS NET: DHCP ACK NOT OBSERVED\n");}
 return true;
}
const AdapterInfo* adapter(){return active?&nic:nullptr;}
const char* status(){return state;}
bool http_get(const char* host,const char* path,char* output,unsigned int capacity,unsigned int& output_length,unsigned short& status_code){
 if(!active||!nic.ipv4_address||!nic.dns_server){serial("XYS NET: HTTP GET BLOCKED / NO DHCP LEASE\n");return false;}
 serial("XYS NET: HTTP GET ");serial(host);serial(path);serial("\n");
 u32 address=0;if(!dns_resolve_host(host,nic.dns_server,address)){serial("XYS NET: HTTP DNS RESOLUTION FAILED\n");return false;}
 serial("XYS NET: HTTP HOST ");print_ip(address);serial("\n");
 if(!tcp_http_fetch(address,host,path,output,capacity,output_length,status_code)){set_state("HTTP TCP FETCH FAILED");serial("XYS NET: HTTP TCP FETCH FAILED\n");return false;}
 set_state("NETWORK ONLINE / HTTP READY");
 serial("XYS NET: HTTP FETCH COMPLETE / STATUS ");hex64(status_code);serial(" / BYTES ");hex64(output_length);serial("\n");
 return true;
}
}