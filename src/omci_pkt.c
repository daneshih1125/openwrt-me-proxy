// omci_pkt.c
#include <stdio.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "omci_comm.h"

int main(int argc, char *argv[]) {
	if (argc < 5) {
		printf("Usage: %s get <cid> <iid> <mask>\n", argv[0]);
		printf("       %s set <cid> <iid> <mask> <data>\n", argv[0]);
		return 1;
	}

	omci_cmd_t cmd = {0};
	strncpy(cmd.method, argv[1], 7);
	cmd.class_id = atoi(argv[2]);
	cmd.inst_id = atoi(argv[3]);
	strncpy(cmd.attr_mask, argv[4], 7);
	if (argc == 6) strncpy(cmd.attr_data, argv[5], 63);

	int fd = open(FIFO_PATH, O_WRONLY);
	if (fd < 0) {
		perror("Open FIFO failed (Is omci_app running?)");
		return 1;
	}
	write(fd, &cmd, sizeof(cmd));
	close(fd);
	return 0;
}
