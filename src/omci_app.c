// omci_app.c
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <libubus.h>
#include <libubox/blobmsg_json.h>
#include <syslog.h>
#include "omci_comm.h"

static struct ubus_context *ctx;
static uint32_t obj_id;

void get_cb(struct ubus_request *req, int type, struct blob_attr *msg) {
	struct blob_attr *tb[2];
	static struct blobmsg_policy p[2] = {
		{ .name = "result", .type = BLOBMSG_TYPE_INT32 },
		{ .name = "attr_data", .type = BLOBMSG_TYPE_STRING },
	};

	blobmsg_parse(p, 2, tb, blobmsg_data(msg), blobmsg_len(msg));

	if (tb[0]) {
		int res = blobmsg_get_u32(tb[0]);
		printf("[OMCI_APP] Status: %d %s\n", res, (res == 4) ? "(Not Support)" : "(Success)");
	}

	if (tb[1]) {
		printf("[OMCI_APP] Data: %s\n", blobmsg_get_string(tb[1]));
	}
}

void handle_packet(omci_cmd_t *cmd) {
	printf("[OMCI_APP] Received Packet: %s ME:%d Inst:%d Mask:%s\n",
			cmd->method, cmd->class_id, cmd->inst_id, cmd->attr_mask);

	struct blob_buf b = {0};
	blob_buf_init(&b, 0);
	blobmsg_add_u32(&b, "class_id", cmd->class_id);
	blobmsg_add_u32(&b, "inst_id", cmd->inst_id);
	blobmsg_add_string(&b, "attr_mask", cmd->attr_mask);
	if (strcmp(cmd->method, "set") == 0) {
		blobmsg_add_string(&b, "attr_data", cmd->attr_data);
	}

	ubus_invoke(ctx, obj_id, cmd->method, b.head, get_cb, NULL, 1000);
	blob_buf_free(&b);
}

int main() {
	openlog("omci_app", LOG_PID, LOG_DAEMON);
	mkfifo(FIFO_PATH, 0666);
	ctx = ubus_connect(NULL);

	if (ubus_lookup_id(ctx, "omci.me_proxy", &obj_id) != 0) return -1;

	printf("[OMCI App] Daemon started, listening on %s...\n", FIFO_PATH);
	while (1) {
		int fd = open(FIFO_PATH, O_RDWR);
		omci_cmd_t cmd;
		if (fd < 0) return -1;

		int n = read(fd, &cmd, sizeof(cmd));
		if (n > 0) {
			handle_packet(&cmd);
			ubus_handle_event(ctx); 
		} else {
			usleep(10000); // 10ms
		}
	}
	exit(0);
}
