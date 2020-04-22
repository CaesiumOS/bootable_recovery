/*
 * Copyright (C) 2020 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "recovery_ui/device.h"
#include "recovery_ui/tv_ui.h"

#include <android-base/logging.h>
#include <android-base/properties.h>

#include <arpa/inet.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <linux/route.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

static const std::string INTERFACE("eth0");

static constexpr int PORT_BOOTP_SERVER = 67;
static constexpr int PORT_BOOTP_CLIENT = 68;
static constexpr int OP_BOOTREQUEST = 1;
static constexpr int OP_BOOTREPLY = 2;
static constexpr int FLAGS_BROADCAST = 0x8000;
static constexpr int HTYPE_ETHER = 1;
static constexpr int DHCP_MSG_FIXED_SIZE = 236;

// First four bytes of options are a cookie to indicate that
// the payload are DHCP options as opposed to some other BOOTP
// extension.
static constexpr int OPT_COOKIE1 = 0x63;
static constexpr int OPT_COOKIE2 = 0x82;
static constexpr int OPT_COOKIE3 = 0x53;
static constexpr int OPT_COOKIE4 = 0x63;

// BOOTP/DHCP options - see RFC 2132
static constexpr int OPT_PAD = 0;
static constexpr int OPT_SUBNET_MASK = 1;     // 4 <ipaddr>
static constexpr int OPT_GATEWAY = 3;         // 4*n <ipaddr> * n
static constexpr int OPT_DNS = 6;             // 4*n <ipaddr> * n
static constexpr int OPT_BROADCAST_ADDR = 28; // 4 <ipaddr>
static constexpr int OPT_REQUESTED_IP = 50;   // 4 <ipaddr>
static constexpr int OPT_LEASE_TIME = 51;     // 4 <seconds>
static constexpr int OPT_MESSAGE_TYPE = 53;   // 1 <msgtype>
static constexpr int OPT_SERVER_ID = 54;      // 4 <ipaddr>
static constexpr int OPT_PARAMETER_LIST = 55; // n <optcode> * n
static constexpr int OPT_END = 255;

// DHCP message types
static constexpr int DHCPDISCOVER = 1;
static constexpr int DHCPOFFER = 2;
static constexpr int DHCPREQUEST = 3;
static constexpr int DHCPDECLINE = 4;
static constexpr int DHCPACK = 5;
static constexpr int DHCPNAK = 6;
static constexpr int DHCPRELEASE = 7;
static constexpr int DHCPINFORM = 8;

static constexpr int STATE_SELECTING = 1;
static constexpr int STATE_REQUESTING = 2;

static constexpr int TIMEOUT_INITIAL = 4000;
static constexpr int TIMEOUT_MAX = 32000;

struct dhcp_msg {
  uint8_t op;           // BOOTREQUEST / BOOTREPLY
  uint8_t htype;        // hw addr type
  uint8_t hlen;         // hw addr len
  uint8_t hops;         // client set to 0
  uint32_t xid;         // transaction id
  uint16_t secs;        // seconds since start of acq
  uint16_t flags;
  uint32_t ciaddr;      // client IP addr
  uint32_t yiaddr;      // your (client) IP addr
  uint32_t siaddr;      // ip addr of next server (DHCPOFFER and DHCPACK)
  uint32_t giaddr;      // relay agent IP addr
  uint8_t chaddr[16];   // client hw addr
  char sname[64];       // asciiz server hostname
  char file[128];       // asciiz boot file name
  uint8_t options[1024];  // optional parameters
};

static uint8_t* init_dhcp_msg(struct dhcp_msg* msg, const int type,
                              const void* hwaddr, const uint32_t xid) {
  uint8_t *x;

  memset(msg, 0, sizeof(struct dhcp_msg));
  msg->op = OP_BOOTREQUEST;
  msg->htype = HTYPE_ETHER;
  msg->hlen = 6;
  msg->hops = 0;
  msg->flags = htons(FLAGS_BROADCAST);
  msg->xid = xid;

  memcpy(msg->chaddr, hwaddr, 6);
  x = msg->options;
  *x++ = OPT_COOKIE1;
  *x++ = OPT_COOKIE2;
  *x++ = OPT_COOKIE3;
  *x++ = OPT_COOKIE4;
  *x++ = OPT_MESSAGE_TYPE;
  *x++ = 1;
  *x++ = type;

  return x;
}

static int init_dhcp_discover_msg(struct dhcp_msg* msg, const void* hwaddr, const uint32_t xid) {
  uint8_t *x = init_dhcp_msg(msg, DHCPDISCOVER, hwaddr, xid);
  *x++ = OPT_PARAMETER_LIST;
  *x++ = 4;
  *x++ = OPT_SUBNET_MASK;
  *x++ = OPT_GATEWAY;
  *x++ = OPT_DNS;
  *x++ = OPT_BROADCAST_ADDR;
  *x++ = OPT_END;

  return DHCP_MSG_FIXED_SIZE + (x - msg->options);
}

static int init_dhcp_request_msg(struct dhcp_msg* msg, const void* hwaddr, const uint32_t xid,
                                 const uint32_t ipaddr, const uint32_t serveraddr) {
  uint8_t *x = init_dhcp_msg(msg, DHCPREQUEST, hwaddr, xid);
  *x++ = OPT_PARAMETER_LIST;
  *x++ = 4;
  *x++ = OPT_SUBNET_MASK;
  *x++ = OPT_GATEWAY;
  *x++ = OPT_DNS;
  *x++ = OPT_BROADCAST_ADDR;
  *x++ = OPT_REQUESTED_IP;
  *x++ = 4;
  memcpy(x, &ipaddr, 4);
  x +=  4;
  *x++ = OPT_SERVER_ID;
  *x++ = 4;
  memcpy(x, &serveraddr, 4);
  x += 4;
  *x++ = OPT_END;

  return DHCP_MSG_FIXED_SIZE + (x - msg->options);
}

static int open_raw_socket(const uint8_t* hwaddr, const int if_index) {
  int s;
  struct sockaddr_ll bindaddr;

  if ((s = socket(PF_PACKET, SOCK_DGRAM, htons(ETH_P_IP))) < 0) {
    LOG(ERROR) << "socket(PF_PACKET)";
    return -1;
  }

  memset(&bindaddr, 0, sizeof(bindaddr));
  bindaddr.sll_family = AF_PACKET;
  bindaddr.sll_protocol = htons(ETH_P_IP);
  bindaddr.sll_halen = ETH_ALEN;
  memcpy(bindaddr.sll_addr, hwaddr, ETH_ALEN);
  bindaddr.sll_ifindex = if_index;

  if (bind(s, reinterpret_cast<struct sockaddr*>(&bindaddr), sizeof(bindaddr)) < 0) {
    LOG(ERROR) << "Cannot bind raw socket to interface";
    close(s);
    return -1;
  }

  return s;
}

static uint32_t checksum(const void* buffer, uint32_t count, const uint32_t startsum) {
  const uint16_t *up = reinterpret_cast<const uint16_t*>(buffer);
  uint32_t sum = startsum;
  uint32_t upper16;

  while (count > 1) {
    sum += *up++;
    count -= 2;
  }
  if (count > 0) {
    sum += static_cast<uint16_t>(*reinterpret_cast<const uint8_t *>(up));
  }
  while ((upper16 = (sum >> 16)) != 0) {
    sum = (sum & 0xFFFF) + upper16;
  }
  return sum;
}

static uint32_t finish_sum(const uint32_t sum) {
  return ~sum & 0xFFFF;
}

static int send_packet(const int s, const int if_index, const struct dhcp_msg& msg, const int size,
                       const uint32_t saddr, const uint32_t daddr, const uint32_t sport,
                       const uint32_t dport) {
  struct iphdr ip;
  struct udphdr udp;
  struct iovec iov[3];
  uint32_t udpsum;
  uint16_t temp;
  struct msghdr msghdr;
  struct sockaddr_ll destaddr;

  ip.version = IPVERSION;
  ip.ihl = sizeof(ip) >> 2;
  ip.tos = 0;
  ip.tot_len = htons(sizeof(ip) + sizeof(udp) + size);
  ip.id = 0;
  ip.frag_off = 0;
  ip.ttl = IPDEFTTL;
  ip.protocol = IPPROTO_UDP;
  ip.check = 0;
  ip.saddr = saddr;
  ip.daddr = daddr;
  ip.check = finish_sum(checksum(&ip, sizeof(ip), 0));

  udp.source = htons(sport);
  udp.dest = htons(dport);
  udp.len = htons(sizeof(udp) + size);
  udp.check = 0;

  // Calculate checksum for pseudo header
  udpsum = checksum(&ip.saddr, sizeof(ip.saddr), 0);
  udpsum = checksum(&ip.daddr, sizeof(ip.daddr), udpsum);
  temp = htons(IPPROTO_UDP);
  udpsum = checksum(&temp, sizeof(temp), udpsum);
  temp = udp.len;
  udpsum = checksum(&temp, sizeof(temp), udpsum);

  // Add in the checksum for the udp header
  udpsum = checksum(&udp, sizeof(udp), udpsum);

  // Add in the checksum for the data
  udpsum = checksum(reinterpret_cast<const void*>(&msg), size, udpsum);
  udp.check = finish_sum(udpsum);

  iov[0].iov_base = reinterpret_cast<char*>(&ip);
  iov[0].iov_len = sizeof(ip);
  iov[1].iov_base = reinterpret_cast<char*>(&udp);
  iov[1].iov_len = sizeof(udp);
  iov[2].iov_base = const_cast<char*>(reinterpret_cast<const char*>(&msg));
  iov[2].iov_len = size;
  memset(&destaddr, 0, sizeof(destaddr));
  destaddr.sll_family = AF_PACKET;
  destaddr.sll_protocol = htons(ETH_P_IP);
  destaddr.sll_ifindex = if_index;
  destaddr.sll_halen = ETH_ALEN;
  memcpy(destaddr.sll_addr, "\xff\xff\xff\xff\xff\xff", ETH_ALEN);

  msghdr.msg_name = &destaddr;
  msghdr.msg_namelen = sizeof(destaddr);
  msghdr.msg_iov = iov;
  msghdr.msg_iovlen = sizeof(iov) / sizeof(struct iovec);
  msghdr.msg_flags = 0;
  msghdr.msg_control = 0;
  msghdr.msg_controllen = 0;
  return sendmsg(s, &msghdr, 0);
}

static int receive_packet(const int s, struct dhcp_msg* msg) {
  int nread;
  int is_valid;
  struct dhcp_packet {
    struct iphdr ip;
    struct udphdr udp;
    struct dhcp_msg dhcp;
  } packet;
  int dhcp_size;
  uint32_t sum;
  uint16_t temp;
  uint32_t saddr, daddr;

  nread = read(s, &packet, sizeof(packet));
  if (nread < 0) {
    return -1;
  }
  // The raw packet interface gives us all packets received by the
  // network interface. We need to filter out all packets that are
  // not meant for us.
  is_valid = 0;
  if (nread < (int)(sizeof(struct iphdr) + sizeof(struct udphdr))) {
    LOG(INFO) << "Packet is too small to be a UDP datagram";
  } else if (packet.ip.version != IPVERSION || packet.ip.ihl != (sizeof(packet.ip) >> 2)) {
    LOG(INFO) << "Not a valid IP packet";
  } else if (nread < ntohs(packet.ip.tot_len)) {
    LOG(INFO) << "Packet was truncated";
  } else if (packet.ip.protocol != IPPROTO_UDP) {
    LOG(INFO) << "IP protocol is not UDP";
  } else if (packet.udp.dest != htons(PORT_BOOTP_CLIENT)) {
    LOG(INFO) << "UDP dest port is not DHCP client";
  } else {
    is_valid = 1;
  }

  if (!is_valid) {
    return -1;
  }

  // Seems like it's probably a valid DHCP packet
  // validate IP header checksum
  sum = finish_sum(checksum(&packet.ip, sizeof(packet.ip), 0));
  if (sum != 0) {
    LOG(WARNING) << "IP header checksum failure";
    return -1;
  }
  // Validate the UDP checksum.
  // Since we don't need the IP header anymore, we "borrow" it
  // to construct the pseudo header used in the checksum calculation.
  dhcp_size = ntohs(packet.udp.len) - sizeof(packet.udp);
  // check validity of dhcp_size.
  // 1) cannot be negative or zero.
  // 2) src buffer contains enough bytes to copy
  // 3) cannot exceed destination buffer
  if ((dhcp_size <= 0) || (nread - sizeof(struct iphdr) - sizeof(struct udphdr) < dhcp_size) ||
      sizeof(struct dhcp_msg) < dhcp_size) {
    LOG(WARNING) << "Malformed Packet";
    return -1;
  }
  saddr = packet.ip.saddr;
  daddr = packet.ip.daddr;
  nread = ntohs(packet.ip.tot_len);
  memset(&packet.ip, 0, sizeof(packet.ip));
  packet.ip.saddr = saddr;
  packet.ip.daddr = daddr;
  packet.ip.protocol = IPPROTO_UDP;
  packet.ip.tot_len = packet.udp.len;
  temp = packet.udp.check;
  packet.udp.check = 0;
  sum = finish_sum(checksum(&packet, nread, 0));
  packet.udp.check = temp;
  if (!sum)
    sum = finish_sum(sum);
  if (temp != sum) {
    LOG(WARNING) << "UDP header checksum failure";
    return -1;
  }
  memcpy(reinterpret_cast<void*>(msg), &packet.dhcp, dhcp_size);
  return dhcp_size;
}

static int send_message(const int sock, const int if_index,
                        const struct dhcp_msg& msg, const int size) {
  return send_packet(sock, if_index, msg, size, INADDR_ANY, INADDR_BROADCAST,
                     PORT_BOOTP_CLIENT, PORT_BOOTP_SERVER);
}

static bool is_valid_reply(const struct dhcp_msg& msg, const struct dhcp_msg& reply, const int sz) {
  if (sz < DHCP_MSG_FIXED_SIZE) {
    LOG(INFO) << "Wrong size";
    return false;
  }
  if (reply.op != OP_BOOTREPLY) {
    LOG(INFO) << "Wrong Op";
    return false;
  }
  if (reply.xid != msg.xid) {
    LOG(INFO) << "Wrong Xid";
    return false;
  }
  if (reply.htype != msg.htype) {
    LOG(INFO) << "Wrong Htype";
    return false;
  }
  if (reply.hlen != msg.hlen) {
    LOG(INFO) << "Wrong Hlen";
    return false;
  }
  if (memcmp(msg.chaddr, reply.chaddr, msg.hlen)) {
    LOG(INFO) << "Wrong chaddr";
    return false;
  }
  return true;
}

static in_addr_t prefixLengthToIpv4Netmask(const int prefix_length) {
  in_addr_t mask = 0;

  // C99 (6.5.7): shifts of 32 bits have undefined results
  if (prefix_length <= 0 || prefix_length > 32) {
    return 0;
  }

  mask = ~mask << (32 - prefix_length);
  mask = htonl(mask);
  return mask;
}

static int ipv4NetmaskToPrefixLength(const in_addr_t mask) {
  int prefixLength = 0;
  uint32_t m = (uint32_t)ntohl(mask);
  while (m & 0x80000000) {
    prefixLength++;
    m = m << 1;
  }
  return prefixLength;
}

static void ifc_init_ifr(struct ifreq *ifr) {
  memset(ifr, 0, sizeof(struct ifreq));
  strncpy(ifr->ifr_name, INTERFACE.c_str(), IFNAMSIZ);
  ifr->ifr_name[IFNAMSIZ - 1] = 0;
}

static void init_sockaddr_in(struct sockaddr *sa, const in_addr_t addr) {
  struct sockaddr_in *sin = reinterpret_cast<struct sockaddr_in*>(sa);
  sin->sin_family = AF_INET;
  sin->sin_port = 0;
  sin->sin_addr.s_addr = addr;
}

static int ifc_set_flags(const int ctl_sock, const unsigned set, const unsigned clr) {
  struct ifreq ifr;
  ifc_init_ifr(&ifr);

  if (ioctl(ctl_sock, SIOCGIFFLAGS, &ifr) < 0) return -1;
  ifr.ifr_flags = (ifr.ifr_flags & (~clr)) | set;
  return ioctl(ctl_sock, SIOCSIFFLAGS, &ifr);
}

static int ifc_up(const int ctl_sock) {
  return ifc_set_flags(ctl_sock, IFF_UP, 0);
}

static int ifc_down(const int ctl_sock) {
  return ifc_set_flags(ctl_sock, 0, IFF_UP);
}

static int ifc_set_addr(const int ctl_sock, const in_addr_t addr) {
  struct ifreq ifr;

  ifc_init_ifr(&ifr);
  init_sockaddr_in(&ifr.ifr_addr, addr);

  return ioctl(ctl_sock, SIOCSIFADDR, &ifr);
}

static std::string ifc_get_addr(const int ctl_sock) {
  struct ifreq ifr;
  struct in_addr in_addr;

  ifc_init_ifr(&ifr);
  if (ioctl(ctl_sock, SIOCGIFADDR, &ifr) < 0) {
    return std::string();
  }

  in_addr = reinterpret_cast<struct sockaddr_in*>(&ifr.ifr_addr)->sin_addr;
  return inet_ntoa(in_addr);
}

static int ifc_get_hwaddr(const int ctl_sock, void *ptr) {
  struct ifreq ifr;
  ifc_init_ifr(&ifr);

  if (ioctl(ctl_sock, SIOCGIFHWADDR, &ifr) < 0) return -1;
  memcpy(ptr, &ifr.ifr_hwaddr.sa_data, ETH_ALEN);
  return 0;
}

static int ifc_get_ifindex(const int ctl_sock, int *if_indexp) {
  struct ifreq ifr;
  ifc_init_ifr(&ifr);

  if (ioctl(ctl_sock, SIOCGIFINDEX, &ifr) < 0) return -1;

  *if_indexp = ifr.ifr_ifindex;
  return 0;
}

static int ifc_set_prefixLength(const int ctl_sock, const int prefixLength) {
  struct ifreq ifr;
  if (prefixLength > 32 || prefixLength < 0) return -1;

  in_addr_t mask = prefixLengthToIpv4Netmask(prefixLength);
  ifc_init_ifr(&ifr);
  init_sockaddr_in(&ifr.ifr_addr, mask);

  return ioctl(ctl_sock, SIOCSIFNETMASK, &ifr);
}

static int ifc_act_on_ipv4_route(const int action, const int ctl_sock, const struct in_addr dst,
                                 const int prefix_length, const struct in_addr gw) {
  struct rtentry rt;
  int result;
  in_addr_t netmask;

  memset(&rt, 0, sizeof(rt));
  rt.rt_dst.sa_family = AF_INET;
  rt.rt_dev = const_cast<char*>(INTERFACE.c_str());

  netmask = prefixLengthToIpv4Netmask(prefix_length);
  init_sockaddr_in(&rt.rt_genmask, netmask);
  init_sockaddr_in(&rt.rt_dst, dst.s_addr);
  rt.rt_flags = RTF_UP;

  if (prefix_length == 32) {
    rt.rt_flags |= RTF_HOST;
  }

  if (gw.s_addr != 0) {
    rt.rt_flags |= RTF_GATEWAY;
    init_sockaddr_in(&rt.rt_gateway, gw.s_addr);
  }

  result = ioctl(ctl_sock, action, &rt);
  if (result < 0) {
    if (errno == EEXIST) {
      result = 0;
    } else {
      result = -errno;
    }
  }
  return result;
}

static int ifc_create_default_route(const int ctl_sock, const in_addr_t gw) {
  struct in_addr in_dst, in_gw;

  in_dst.s_addr = 0;
  in_gw.s_addr = gw;

  return ifc_act_on_ipv4_route(SIOCADDRT, ctl_sock, in_dst, 0, in_gw);
}

static int64_t get_msecs() {
  struct timespec ts;

  if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
    return 0;
  }
  return (ts.tv_sec * 1000LL + ts.tv_nsec) / 1000000LL;
}

static const std::string dhcp_type_to_name(uint32_t type) {
  switch(type) {
  case DHCPDISCOVER: return "discover";
  case DHCPOFFER:    return "offer";
  case DHCPREQUEST:  return "request";
  case DHCPDECLINE:  return "decline";
  case DHCPACK:      return "ack";
  case DHCPNAK:      return "nak";
  case DHCPRELEASE:  return "release";
  case DHCPINFORM:   return "inform";
  default:           return "???";
  }
}

// ----------------------------------------------------------------------------
class TvDevice : public Device {
 public:
  explicit TvDevice(TvRecoveryUI* ui);
  virtual ~TvDevice();

  void PreRecovery() override;
  void PreFastboot() override;

 private:
  struct DhcpInfo {
    uint32_t type;
    uint32_t ipaddr;
    uint32_t gateway;
    uint32_t prefixLength;
    uint32_t dns1;
    uint32_t dns2;
    uint32_t serveraddr;
    uint32_t lease;
  };

  int ConfigureInterface(const struct DhcpInfo& info);
  int DecodeDhcpMsg(const struct dhcp_msg& msg, int len, DhcpInfo *info);
  int DoDhcp();
  void SetTitleIpAddress(const bool assigned);

  int ctl_sock_ = -1;
};

TvDevice::TvDevice(TvRecoveryUI* ui)
 : Device(ui) {
  ctl_sock_ = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (ctl_sock_ < 0) {
    PLOG(ERROR) << "Failed to open socket";
    return;
  }
}

TvDevice::~TvDevice() {
  if (ctl_sock_ >= 0) {
    close(ctl_sock_);
  }
}

void TvDevice::PreRecovery() {
  ifc_down(ctl_sock_);
  ifc_set_addr(ctl_sock_, 0);
  SetTitleIpAddress(false);
}

void TvDevice::PreFastboot() {
  android::base::SetProperty("fastbootd.protocol", "tcp");

  bool ip_assigned = false;
  if (ifc_set_addr(ctl_sock_, 0) < 0) {
    LOG(ERROR) << "Failed to set IP address to 0.0.0.0";
    goto set_ip;
  }

  if (ifc_up(ctl_sock_) < 0) {
    LOG(ERROR) << "Failed to bring up interface";
    goto set_ip;
  }

  if (DoDhcp() < 0) {
    LOG(ERROR) << "Failed to DHCP";
    goto set_ip;
  }
  ip_assigned = true;

set_ip:
  SetTitleIpAddress(ip_assigned);
}

int TvDevice::ConfigureInterface(const struct DhcpInfo& info) {
  if (ifc_set_addr(ctl_sock_, info.ipaddr) < 0) {
    PLOG(ERROR) << "Failed to set ipaddr";
    return -1;
  }
  if (ifc_set_prefixLength(ctl_sock_, info.prefixLength) < 0) {
    PLOG(ERROR) << "Failed to set prefixLength";
    return -1;
  }
  if (ifc_create_default_route(ctl_sock_, info.gateway) < 0) {
    PLOG(ERROR) << "Failed to set default route";
    return -1;
  }

  return 0;
}

int TvDevice::DecodeDhcpMsg(const struct dhcp_msg& msg, int len, DhcpInfo *info) {
  const uint8_t *x;
  unsigned int opt;
  int optlen;

  memset(info, 0, sizeof(DhcpInfo));
  if (len < (DHCP_MSG_FIXED_SIZE + 4)) return -1;

  len -= (DHCP_MSG_FIXED_SIZE + 4);

  if (msg.options[0] != OPT_COOKIE1) return -1;
  if (msg.options[1] != OPT_COOKIE2) return -1;
  if (msg.options[2] != OPT_COOKIE3) return -1;
  if (msg.options[3] != OPT_COOKIE4) return -1;

  x = msg.options + 4;

  while (len > 2) {
    opt = *x++;
    if (opt == OPT_PAD) {
      len--;
      continue;
    }
    if (opt == OPT_END) {
      break;
    }
    optlen = *x++;
    len -= 2;
    if (optlen > len) {
      break;
    }
    switch(opt) {
    case OPT_SUBNET_MASK:
      if (optlen >= 4) {
        in_addr_t mask;
        memcpy(&mask, x, 4);
        info->prefixLength = ipv4NetmaskToPrefixLength(mask);
      }
      break;
    case OPT_GATEWAY:
      if (optlen >= 4) memcpy(&info->gateway, x, 4);
      break;
    case OPT_DNS:
      if (optlen >= 4) memcpy(&info->dns1, x + 0, 4);
      if (optlen >= 8) memcpy(&info->dns2, x + 4, 4);
      break;
    case OPT_LEASE_TIME:
      if (optlen >= 4) {
        memcpy(&info->lease, x, 4);
        info->lease = ntohl(info->lease);
      }
      break;
    case OPT_SERVER_ID:
      if (optlen >= 4) memcpy(&info->serveraddr, x, 4);
      break;
    case OPT_MESSAGE_TYPE:
      info->type = *x;
      break;
    default:
      break;
    }
    x += optlen;
    len -= optlen;
  }

  info->ipaddr = msg.yiaddr;

  return 0;
}

int TvDevice::DoDhcp() {
  dhcp_msg discover_msg;
  dhcp_msg request_msg;
  dhcp_msg reply;
  dhcp_msg *msg;
  DhcpInfo info;
  int s, r, size;
  int valid_reply;
  uint32_t xid;
  unsigned char hwaddr[6];
  struct pollfd pfd;
  unsigned int state;
  unsigned int timeout;
  int if_index;

  xid = static_cast<uint32_t>(get_msecs());

  if (ifc_get_hwaddr(ctl_sock_, hwaddr)) {
    LOG(ERROR) << "Failed to obtain interface address";
    return -1;
  }
  if (ifc_get_ifindex(ctl_sock_, &if_index)) {
    LOG(ERROR) << "Failed to  obtain interface index";
    return -1;
  }

  s = open_raw_socket(hwaddr, if_index);

  timeout = TIMEOUT_INITIAL;
  state = STATE_SELECTING;
  info.type = 0;
  goto transmit;

  for (;;) {
    pfd.fd = s;
    pfd.events = POLLIN;
    pfd.revents = 0;
    r = poll(&pfd, 1, timeout);

    if (r == 0) {
      if (timeout >= TIMEOUT_MAX) {
        LOG(WARNING) << "timed out";
        if (info.type == DHCPOFFER ) {
          LOG(INFO) << "No acknowledgement from DHCP server, configuring with offered parameters";
          return ConfigureInterface(info);
        }
        errno = ETIME;
        close(s);
        return -1;
      }
      timeout *= 2;

transmit:
      size = 0;
      msg = nullptr;
      switch(state) {
      case STATE_SELECTING:
        msg = &discover_msg;
        size = init_dhcp_discover_msg(msg, hwaddr, xid);
        break;
      case STATE_REQUESTING:
        msg = &request_msg;
        size = init_dhcp_request_msg(msg, hwaddr, xid, info.ipaddr, info.serveraddr);
        break;
      default:
        r = 0;
      }
      if (size != 0) {
        r = send_message(s, if_index, *msg, size);
        if (r < 0) {
          PLOG(ERROR) << "Failed to send dhcp msg";
        }
      }
      continue;
    }

    if (r < 0) {
      if ((errno == EAGAIN) || (errno == EINTR)) {
        continue;
      }
      LOG(ERROR) << "Failed to poll";
      return -1;
    }

    errno = 0;
    r = receive_packet(s, &reply);
    if (r < 0) {
      if (errno != 0) {
        PLOG(DEBUG) << "Failed to receive_packet";
        if (errno == ENETDOWN || errno == ENXIO) {
          return -1;
        }
      }
      continue;
    }

    DecodeDhcpMsg(reply, r, &info);

    if (state == STATE_SELECTING) {
      valid_reply = is_valid_reply(discover_msg, reply, r);
    } else {
      valid_reply = is_valid_reply(request_msg, reply, r);
    }
    if (!valid_reply) {
      LOG(DEBUG) << "invalid reply";
      continue;
    }

    switch(state) {
    case STATE_SELECTING:
      if (info.type == DHCPOFFER) {
        state = STATE_REQUESTING;
        timeout = TIMEOUT_INITIAL;
        xid++;
        goto transmit;
      }
      break;
    case STATE_REQUESTING:
      if (info.type == DHCPACK) {
        LOG(INFO) << "onfiguring ...";
        close(s);
        return ConfigureInterface(info);
      } else if (info.type == DHCPNAK) {
        LOG(ERROR) << "configuration request denied";
        close(s);
        return -1;
      } else {
        LOG(INFO) << "ignoring " + dhcp_type_to_name(info.type) + " message in state " << state;
      }
      break;
    }
  }
  close(s);
  return 0;
}

void TvDevice::SetTitleIpAddress(const bool assigned) {
  std::string ip_addr;
  if (!assigned) {
    goto set_ip;
  }

  ip_addr = ifc_get_addr(ctl_sock_);
  LOG(INFO) << "IP address is " + ip_addr;

set_ip:
  (reinterpret_cast<TvRecoveryUI*>(GetUI()))->SetIpAddress(ip_addr);
}

// ----------------------------------------------------------------------------
Device* make_device() {
  return new TvDevice(new TvRecoveryUI);
}
