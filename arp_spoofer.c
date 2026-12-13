#include <sys/socket.h>
#include <sys/types.h>
#include <ifaddrs.h>
#include <netinet/if_ether.h>  // For ARP structures, EtherTypes, and Opcodes
#include <net/if_arp.h>        // For hardware types like ARPHRD_ETHER
#include <net/ethernet.h>      // For Ethernet header definitions and ETH_ALEN
#include <arpa/inet.h>         // For htons(), inet_pton(), etc.
#include <unistd.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <linux/if_packet.h>
#define DEBUG 1

typedef uint8_t byte;

const uint8_t ETH_HEADER_SIZE = 14;
const uint16_t ETH_PAYLOAD_MAX_SIZE = 1500;
const uint8_t SOCK_DEFAULT_FLAGS = 0;
const uint16_t MAX_ETH_FRAME_SIZE = ETH_HEADER_SIZE + ETH_PAYLOAD_MAX_SIZE;  
const uint8_t MAC_ADDR_LEN = 6;
const uint8_t IPV4_ADDR_LEN = 4;
/*const uint16_t ARP_ETHER_TYPE = 0x0806;
const uint16_t ETH_HW_TYPE = 0x0001;
const uint16_t IPV4_PROT_TYPE = 0x0800;*/
uint8_t src_mac[6];
uint8_t dst_mac[6]; 

typedef enum {
	ERR_NONE,
	ERR_IFADDRS_FAILED,
	ERR_IF_NOT_FOUND
} err_code;

void fill_arp_eth_header(struct ether_header* eth_header)
{
	memcpy(eth_header->ether_shost,src_mac,MAC_ADDR_LEN);
	memcpy(eth_header->ether_dhost,dst_mac,MAC_ADDR_LEN);
	eth_header->ether_type = ETHERTYPE_ARP;
}

struct arp_eth_frame
{
	struct ether_header eth_header;
	struct ether_arp arp_payload;
};


err_code map_if_name_to_mac(const char* if_name,struct sockaddr_ll* if_mac);
void check_opts(bool is_if_specified,bool is_target_specified,bool is_router_specified,char* program_name);

int main(int argc, char** argv)
{
	int option;
	char* if_name=NULL;
	byte target_ipv4_addr[4];
	byte router_ipv4_addr[4];
	bool is_if_specified=false,is_target_specified=false,is_router_specified=false;
	while((option=getopt(argc,argv,":i:t:r:"))!=-1)
	{
		switch(option)
		{
			case 'i':
				if_name=optarg;
				#if DEBUG == 1
				printf("interface name is %s\n",if_name);
				#endif
				is_if_specified=true;
				break;
			case 't':
				if(inet_pton(AF_INET,optarg,target_ipv4_addr)==1)
				{
					#if DEBUG == 1
					printf("target ip is %d.%d.%d.%d\n",target_ipv4_addr[0],target_ipv4_addr[1],target_ipv4_addr[2],target_ipv4_addr[3]);
					#endif
					is_target_specified=true;
				}
				else
				{
					fprintf(stderr,"%s: Please enter a valid target IP\n",argv[0]);
					return EXIT_FAILURE;
				}
				break;
			case 'r':
				if(inet_pton(AF_INET,optarg,router_ipv4_addr)==1)
				{
					#if DEBUG == 1
					printf("router ip is %d.%d.%d.%d\n",router_ipv4_addr[0],router_ipv4_addr[1],router_ipv4_addr[2],router_ipv4_addr[3]);
					#endif
					is_router_specified=true;
				}
				else 
				{
					fprintf(stderr,"%s: Error: Please enter a valid router IP\n",argv[0]);
					return EXIT_FAILURE;
				}
				break;
			case ':':
				fprintf(stderr, "%s: Error: flag '-%c' is missing its argument\n", argv[0], optopt);
		        return EXIT_FAILURE;
			case '?':
				fprintf(stderr, "%s: Error: unknown flag '-%c'.\n", argv[0], optopt);
	           	return EXIT_FAILURE;
		}
	}
	if (optind!=argc)
			fprintf(stderr,"%s: Warning: redundant arguments specified\n",argv[0]);
	check_opts(is_if_specified,is_target_specified,is_router_specified,argv[0]);
	int sock_fd = socket(AF_PACKET,SOCK_RAW,SOCK_DEFAULT_FLAGS);
	if (sock_fd < 0)
	{
		perror("Socket could not be created");
		return EXIT_FAILURE;
	}
	#if DEBUG == 1
	printf("Socket successfully created!\n");
	#endif
	struct arp_eth_frame* eth_arp_frame = malloc(sizeof(struct arp_eth_frame));
	if(eth_arp_frame == NULL)
	{
		perror("Could not allocate the space for the ethernet frame buffer");
		return EXIT_FAILURE;
	}
	#if DEBUG == 1
	printf("Succesfully allocated the space for the frame buffer!\n");
	#endif
	struct sockaddr_ll* if_mac=calloc(1,sizeof(struct sockaddr_ll));
	if(map_if_name_to_mac(if_name,if_mac)!=ERR_NONE)
	{	
		return EXIT_FAILURE;
	}
	byte* raw_if_mac=malloc(if_mac->sll_halen*sizeof(byte));
	memcpy(raw_if_mac,if_mac->sll_addr,if_mac->sll_halen);
	free(if_mac);
	#if DEBUG == 1
	printf("if mac is %02x:%02x:%02x:%02x:%02x:%02x\n",raw_if_mac[0],raw_if_mac[1],raw_if_mac[2],raw_if_mac[3],raw_if_mac[4],raw_if_mac[5]);
	#endif
	close(sock_fd);
	return EXIT_SUCCESS;
}

void check_opts(bool is_if_specified,bool is_target_specified,bool is_router_specified,char* program_name)
{
	if(is_if_specified==false)
		fprintf(stderr,"%s: Error: interface not specified\n",program_name);
	if(is_target_specified==false)
		fprintf(stderr,"%s: Error: target not specified\n",program_name);
	if(is_router_specified==false)
		fprintf(stderr,"%s: Error: router not specified\n",program_name);
	if(is_if_specified==false || is_target_specified==false || is_router_specified==false)
	{
		exit(EXIT_FAILURE);
	}
}

err_code map_if_name_to_mac(const char* if_name,struct sockaddr_ll* if_mac)
{
	struct ifaddrs* ifap;
	bool if_found=false;
	if(getifaddrs(&ifap)==-1)
		return ERR_IFADDRS_FAILED;
	struct ifaddrs* cur_if=ifap;
	while(cur_if!=NULL)
	{
		struct sockaddr* cur_if_addr=cur_if->ifa_addr;
		if (cur_if_addr!=NULL && cur_if_addr->sa_family==AF_PACKET && strcmp(if_name,cur_if->ifa_name)==0)
		{
			memcpy(if_mac,cur_if->ifa_addr,sizeof(struct sockaddr_ll));
			if_found=true;
			break;
		}
		cur_if=cur_if->ifa_next;
	}
	freeifaddrs(ifap);
	return if_found ? ERR_NONE : ERR_IF_NOT_FOUND;
}
