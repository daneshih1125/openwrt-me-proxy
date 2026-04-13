#ifndef __OMCI_COMM_H__
#define __OMCI_COMM_H__

#define FIFO_PATH "/tmp/omci_fifo"

typedef struct {
	char method[8];      // "get" or  "set"
	int class_id;        // OMCI Managed Entity Class ID
	int inst_id;             // Instance ID
	char attr_mask[8];   // attribute mask, Hex string, 8000 -> attribute 1
	char attr_data[128]; // attribute data, Hex string 
} omci_cmd_t;

#endif /* __OMCI_COMM_H__ */
