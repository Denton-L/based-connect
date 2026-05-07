#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "based.h"
#include "bluetooth.h"
#include "log.h"

#define ANY 0x00
#define CN_BASE_PACK_LEN 4

int has_noise_cancelling(unsigned int device_id) {
	switch (device_id) {
		case DEVICE_SOUNDLINK_II:
		case DEVICE_QC35_II:
		case DEVICE_QC35:
		case DEVICE_NC700:
			return 1;
		default:
			return 0;
	}
}

// Loops until exactly n bytes are read; guards against RFCOMM partial delivery.
static int read_exact(int sock, void *buf, size_t n) {
	size_t done = 0;
	while (done < n) {
		int r = read(sock, (uint8_t *)buf + done, n - done);
		if (r <= 0) {
			log_debug("read(%zu) returned %d after %zu/%zu bytes, errno=%d (%s)",
			          n - done, r, done, n, errno, strerror(errno));
			return r ? r : -1;
		}
		log_debug("read(%zu) got %d bytes (%zu/%zu total)", n - done, r, done + r, n);
		done += r;
	}
	return (int)n;
}

static int masked_memcmp(const void *ptr1, const void *ptr2, size_t num, const void *mask) {
	const uint8_t *p1 = ptr1;
	const uint8_t *p2 = ptr2;
	const uint8_t *m  = mask;
	while (num-- > 0) {
		uint8_t mask_byte = *m++;
		uint8_t byte1 = *p1++ & mask_byte;
		uint8_t byte2 = *p2++ & mask_byte;
		if (byte1 != byte2) {
			return byte1 - byte2;
		}
	}
	return 0;
}

static int read_check(int sock, void *receive, size_t receive_n, const void *ack,
		const void *mask) {
	int status = read_exact(sock, receive, receive_n);
	if (status != (int)receive_n) {
		return status ? status : 1;
	}

	log_debug_bytes("received", receive, (int)receive_n);

	int cmp = abs(mask
			? masked_memcmp(ack, receive, receive_n, mask)
			: memcmp(ack, receive, receive_n));
	if (cmp) {
		log_warn_bytes("unexpected bytes", receive, (int)receive_n);
		log_warn_bytes("expected", ack, (int)receive_n);
	}
	return cmp;
}

static int write_check(int sock, const void *send, size_t send_n,
		const void *ack, size_t ack_n) {
	uint8_t buffer[ack_n];

	log_debug_bytes("sending", send, (int)send_n);
	int status = write(sock, send, send_n);
	if (status != (int)send_n) {
		log_warn("write returned %d, expected %zu, errno=%d (%s)",
		         status, send_n, errno, strerror(errno));
		return status ? status : 1;
	}
	return read_check(sock, buffer, sizeof(buffer), ack, NULL);
}

int send_packet(int sock, const void *send, size_t send_n, uint8_t received[MAX_BT_PACK_LEN]) {
	int status = write(sock, send, send_n);
	if (status != (int)send_n) {
		return status ? status : 1;
	}

	return read(sock, received, MAX_BT_PACK_LEN);
}

int init_connection(int sock) {
	static const uint8_t send[] = { 0x00, 0x01, 0x01, 0x00 };
	static const uint8_t ack_prefix[] = { 0x00, 0x01, 0x03 };

	log_debug_bytes("sending init", send, sizeof(send));
	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		log_warn("write returned %d, errno=%d (%s)", status, errno, strerror(errno));
		return status ? status : 1;
	}

	// Read 4-byte header; verify first 3 bytes and use length byte to drain payload.
	uint8_t header[4];
	status = read_exact(sock, header, sizeof(header));
	if (status != sizeof(header)) {
		log_warn("header read failed: status=%d", status);
		return status ? status : 1;
	}
	log_debug_bytes("init header", header, 4);

	if (memcmp(header, ack_prefix, sizeof(ack_prefix)) != 0) {
		log_warn("unexpected init ack: %02x %02x %02x (expected %02x %02x %02x)",
		         header[0], header[1], header[2],
		         ack_prefix[0], ack_prefix[1], ack_prefix[2]);
		return 1;
	}

	log_debug("draining %d firmware version bytes", header[3]);
	uint8_t garbage[header[3]];
	status = read_exact(sock, garbage, header[3]);
	if (status != header[3]) {
		log_warn("firmware drain failed: status=%d, expected=%d", status, header[3]);
		return status ? status : 1;
	}
	log_debug_bytes("firmware version", garbage, header[3]);

	log_debug("init complete");
	return 0;
}

int get_device_id(int sock, unsigned int *device_id, unsigned int *index) {
	static const uint8_t send[] = { 0x00, 0x03, 0x01, 0x00 };
	static const uint8_t ack_prefix[] = { 0x00, 0x03, 0x03 };

	log_debug_bytes("sending", send, sizeof(send));
	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		log_warn("write returned %d, errno=%d (%s)", status, errno, strerror(errno));
		return status ? status : 1;
	}

	uint8_t header[4];
	status = read_exact(sock, header, sizeof(header));
	if (status != sizeof(header)) {
		log_warn("header read failed: status=%d", status);
		return status ? status : 1;
	}
	log_debug_bytes("header", header, 4);

	if (memcmp(header, ack_prefix, sizeof(ack_prefix)) != 0) {
		log_warn("unexpected header: %02x %02x %02x", header[0], header[1], header[2]);
		return 1;
	}
	if (header[3] < 3) {
		log_warn("payload too short: %d bytes", header[3]);
		return 1;
	}

	uint8_t payload[header[3]];
	status = read_exact(sock, payload, header[3]);
	if (status != header[3]) {
		log_warn("payload read failed: status=%d, expected=%d", status, header[3]);
		return status ? status : 1;
	}
	log_debug_bytes("payload", payload, header[3]);

	uint16_t device_id_halfword;
	memcpy(&device_id_halfword, payload, sizeof(device_id_halfword));
	*device_id = bswap_16(device_id_halfword);
	*index = payload[2];
	log_debug("device_id=0x%04x index=%u", *device_id, *index);

	return 0;
}

static int get_name(int sock, char name[MAX_NAME_LEN + 1]) {
	static const uint8_t ack[] = { 0x01, 0x02, 0x03, ANY, ANY };
	static const uint8_t mask[] = { 0xff, 0xff, 0xff, 0x00, 0x00 };
	uint8_t buffer[sizeof(ack)];

	int status = read_check(sock, buffer, sizeof(buffer), ack, mask);
	if (status) {
		return status;
	}

	size_t length = buffer[3] - 1;
	status = read_exact(sock, name, length);
	if (status != (int)length) {
		return status ? status : 1;
	}
	name[length] = '\0';

	return 0;
}

int set_name(int sock, const char *name) {
	static uint8_t send[CN_BASE_PACK_LEN + MAX_NAME_LEN] = { 0x01, 0x02, 0x02, ANY };
	size_t length = strlen(name);

	send[3] = length;
	strncpy((char *) &send[CN_BASE_PACK_LEN], name, MAX_NAME_LEN);

	size_t send_size = CN_BASE_PACK_LEN + length;
	int status = write(sock, send, send_size);
	if (status != (int)send_size) {
		return status ? status : 1;
	}

	char got_name[MAX_NAME_LEN + 1];
	status = get_name(sock, got_name);
	if (status < 0 && errno == EAGAIN) { log_debug("no confirmation (EAGAIN)"); return 0; }
	if (status) return status;

	return abs(strcmp(name, got_name));
}

static int get_prompt_language(int sock, enum PromptLanguage *language) {
	static const uint8_t expected[] = { 0x01, 0x03, 0x03 };
	uint8_t header[4];

	int status = read_exact(sock, header, sizeof(header));
	if (status != sizeof(header)) {
		log_warn("header read failed: status=%d, errno=%d (%s)",
		         status, errno, strerror(errno));
		return status ? status : 1;
	}
	log_debug_bytes("header", header, 4);

	if (memcmp(header, expected, sizeof(expected)) != 0) {
		log_warn("unexpected header: %02x %02x %02x (expected %02x %02x %02x)",
		         header[0], header[1], header[2],
		         expected[0], expected[1], expected[2]);
		return 1;
	}
	if (header[3] < 1) {
		log_warn("payload length zero");
		return 1;
	}

	uint8_t payload[header[3]];
	status = read_exact(sock, payload, header[3]);
	if (status != header[3]) {
		log_warn("payload read failed: status=%d, expected=%d, errno=%d (%s)",
		         status, header[3], errno, strerror(errno));
		return status ? status : 1;
	}
	log_debug_bytes("payload", payload, header[3]);

	*language = payload[0];
	log_debug("language=0x%02x", payload[0]);
	return 0;
}

int set_prompt_language(int sock, enum PromptLanguage language) {
	static uint8_t send[] = { 0x01, 0x03, 0x02, 0x01, ANY };
	send[4] = language;

	log_debug_bytes("sending", send, sizeof(send));
	int status = write(sock, send, sizeof(send));
	if (status != (int)sizeof(send)) {
		log_warn("write returned %d, errno=%d (%s)", status, errno, strerror(errno));
		return status ? status : 1;
	}

	enum PromptLanguage got_language;
	status = get_prompt_language(sock, &got_language);
	if (status < 0 && errno == EAGAIN) {
		log_debug("no confirmation from device (EAGAIN), treating as success");
		return 0;
	}
	if (status) return status;

	log_debug("confirmed language=0x%02x (sent 0x%02x)", got_language, language);
	return language != got_language;
}

int set_voice_prompts(int sock, int on) {
	enum PromptLanguage pl = PL_EN;

	if (on) {
		pl |= VP_MASK;   // 0x21
	} else {
		pl &= ~VP_MASK;  // 0x01
	}

	return set_prompt_language(sock, pl);
}

static int get_auto_off(int sock, enum AutoOff *minutes) {
	static const uint8_t ack[] = { 0x01, 0x04, 0x03, 0x01, ANY };
	static const uint8_t mask[] = { 0xff, 0xff, 0xff, 0xff, 0x00 };
	uint8_t buffer[sizeof(ack)];

	int status = read_check(sock, buffer, sizeof(buffer), ack, mask);
	if (status) {
		return status;
	}

	*minutes = buffer[4];
	return 0;
}

int set_auto_off(int sock, enum AutoOff minutes) {
	static uint8_t send[] = { 0x01, 0x04, 0x02, 0x01, ANY };
	send[4] = minutes;

	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		return status ? status : 1;
	}

	enum AutoOff got_minutes;
	status = get_auto_off(sock, &got_minutes);
	if (status < 0 && errno == EAGAIN) { log_debug("no confirmation (EAGAIN)"); return 0; }
	if (status) return status;

	return minutes != got_minutes;
}

static int get_noise_cancelling(int sock, enum NoiseCancelling *level) {
	static const uint8_t ack[] = { 0x01, 0x06, 0x03, 0x02, ANY, 0x0b };
	static const uint8_t mask[] = { 0xff, 0xff, 0xff, 0xff, 0x00, 0xff };
	uint8_t buffer[sizeof(ack)];

	int status = read_check(sock, buffer, sizeof(buffer), ack, mask);
	if (status) {
		return status;
	}

	*level = buffer[4];
	return 0;
}

int set_noise_cancelling(int sock, enum NoiseCancelling level) {
	static uint8_t send[] = { 0x01, 0x06, 0x02, 0x01, ANY };
	send[4] = level;

	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		return status ? status : 1;
	}

	enum NoiseCancelling got_level;
	status = get_noise_cancelling(sock, &got_level);
	if (status < 0 && errno == EAGAIN) { log_debug("no confirmation (EAGAIN)"); return 0; }
	if (status) return status;

	return level != got_level;
}

int get_device_status(int sock, char name[MAX_NAME_LEN + 1], enum PromptLanguage *language,
		enum AutoOff *minutes, enum NoiseCancelling *level) {
	unsigned int device_id;
	unsigned int index;
	int status = get_device_id(sock, &device_id, &index);
	if (status) {
		return status;
	}

	static const uint8_t send[] = { 0x01, 0x01, 0x05, 0x00 };
	status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		return status ? status : 1;
	}

	static const uint8_t ack1[] = { 0x01, 0x01, 0x07, 0x00 };
	uint8_t buffer1[sizeof(ack1)];

	status = read_check(sock, buffer1, sizeof(buffer1), ack1, NULL);
	if (status) {
		return status;
	}

	status = get_name(sock, name);
	if (status) {
		return status;
	}

	status = get_prompt_language(sock, language);
	if (status) {
		return status;
	}

	status = get_auto_off(sock, minutes);
	if (status) {
		return status;
	}

	if (has_noise_cancelling(device_id)) {
		status = get_noise_cancelling(sock, level);
		if (status) {
			return status;
		}
	} else {
		*level = NC_DNE;
	}

	static const uint8_t ack2[] = { 0x01, 0x01, 0x06, 0x00 };
	uint8_t buffer2[sizeof(ack2)];
	return read_check(sock, buffer2, sizeof(buffer2), ack2, NULL);
}

int set_pairing(int sock, enum Pairing pairing) {
	static uint8_t send[] = { 0x04, 0x08, 0x05, 0x01, ANY };
	static uint8_t ack[] = { 0x04, 0x08, 0x06, 0x01, ANY };
	send[4] = pairing;
	ack[4] = pairing;
	int status = write_check(sock, send, sizeof(send), ack, sizeof(ack));
	if (status < 0 && errno == EAGAIN) { log_debug("no confirmation (EAGAIN)"); return 0; }
	return status;
}

int get_firmware_version(int sock, char version[VER_STR_LEN]) {
	static const uint8_t send[] = { 0x00, 0x05, 0x01, 0x00 };
	static const uint8_t ack_prefix[] = { 0x00, 0x05, 0x03 };

	log_debug_bytes("sending", send, sizeof(send));
	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		log_warn("write returned %d, errno=%d (%s)", status, errno, strerror(errno));
		return status ? status : 1;
	}

	uint8_t header[4];
	status = read_exact(sock, header, sizeof(header));
	if (status != sizeof(header)) {
		log_warn("header read failed: status=%d", status);
		return status ? status : 1;
	}
	log_debug_bytes("header", header, 4);

	if (memcmp(header, ack_prefix, sizeof(ack_prefix)) != 0) {
		log_warn("unexpected header: %02x %02x %02x", header[0], header[1], header[2]);
		return 1;
	}

	int len = header[3] < VER_STR_LEN ? header[3] : VER_STR_LEN - 1;
	status = read_exact(sock, version, len);
	if (status != len) {
		log_warn("version read failed: status=%d, expected=%d", status, len);
		return status ? status : 1;
	}
	version[len] = '\0';
	log_debug("version: %s", version);

	// Drain any extra bytes beyond what fits in the buffer.
	int remaining = header[3] - len;
	if (remaining > 0) {
		uint8_t drain[remaining];
		read_exact(sock, drain, remaining);
	}

	return 0;
}

int get_serial_number(int sock, char serial[0x100]) {
	static const uint8_t send[] = { 0x00, 0x07, 0x01, 0x00 };
	static const uint8_t ack[] = { 0x00, 0x07, 0x03 };

	int status = write_check(sock, send, sizeof(send), ack, sizeof(ack));
	if (status) {
		return status;
	}

	uint8_t length;
	status = read_exact(sock, &length, 1);
	if (status != 1) {
		return status ? status : 1;
	}

	status = read_exact(sock, serial, length);
	if (status != length) {
		return status ? status : 1;
	}
	serial[length] = '\0';

	return 0;
}

int get_battery_level(int sock, unsigned int *level) {
	static const uint8_t send[] = { 0x02, 0x02, 0x01, 0x00 };
	static const uint8_t ack_prefix[] = { 0x02, 0x02, 0x03 };

	log_debug_bytes("sending", send, sizeof(send));
	int status = write(sock, send, sizeof(send));
	if (status != sizeof(send)) {
		log_warn("write returned %d, errno=%d (%s)", status, errno, strerror(errno));
		return status ? status : 1;
	}

	uint8_t header[4];
	status = read_exact(sock, header, sizeof(header));
	if (status != sizeof(header)) {
		log_warn("header read failed: status=%d", status);
		return status ? status : 1;
	}
	log_debug_bytes("header", header, 4);

	if (memcmp(header, ack_prefix, sizeof(ack_prefix)) != 0) {
		log_warn("unexpected header: %02x %02x %02x", header[0], header[1], header[2]);
		return 1;
	}
	if (header[3] < 1) {
		log_warn("payload too short: %d bytes", header[3]);
		return 1;
	}

	uint8_t payload[header[3]];
	status = read_exact(sock, payload, header[3]);
	if (status != header[3]) {
		log_warn("payload read failed: status=%d, expected=%d", status, header[3]);
		return status ? status : 1;
	}
	log_debug_bytes("payload", payload, header[3]);

	*level = payload[0];
	log_debug("battery=%u%%", *level);
	return 0;
}

int get_device_info(int sock, bdaddr_t address, struct Device *device) {
	static uint8_t send[10] = { 0x04, 0x05, 0x01, BT_ADDR_LEN };
	static const uint8_t ack[] = { 0x04, 0x05, 0x03 };

	memcpy(&send[4], &address.b, BT_ADDR_LEN);

	int status = write_check(sock, send, sizeof(send), ack, sizeof(ack));
	if (status) {
		return status;
	}

	uint8_t length;
	status = read_exact(sock, &length, 1);
	if (status != 1) {
		return status ? status : 1;
	}

	status = read_exact(sock, &device->address.b, BT_ADDR_LEN);
	if (status != BT_ADDR_LEN) {
		return status ? status : 1;
	}
	length -= BT_ADDR_LEN;

	status = memcmp(&address.b, &device->address.b, BT_ADDR_LEN);
	if (status) {
		return abs(status);
	}

	uint8_t status_byte;
	status = read_exact(sock, &status_byte, 1);
	if (status != 1) {
		return status ? status : 1;
	}
	length -= 1;

	device->status = status_byte;

	// TODO: figure out what the first byte of garbage is for
	uint8_t garbage[2];
	status = read_exact(sock, &garbage, sizeof(garbage));
	if (status != sizeof(garbage)) {
		return status ? status : 1;
	}
	length -= sizeof(garbage);

	status = read_exact(sock, device->name, length);
	if (status != length) {
		return status ? status : 1;
	}
	device->name[length] = '\0';

	return 0;
}

int get_paired_devices(int sock, bdaddr_t addresses[MAX_NUM_DEVICES], size_t *num_devices,
		enum DevicesConnected *connected) {
	static const uint8_t send[] = { 0x04, 0x04, 0x01, 0x00 };
	static const uint8_t ack[] = { 0x04, 0x04, 0x03 };

	int status = write_check(sock, send, sizeof(send), ack, sizeof(ack));
	if (status) {
		return status;
	}

	uint8_t num_devices_byte;
	status = read_exact(sock, &num_devices_byte, 1);
	if (status != 1) {
		return status ? status : 1;
	}

	// num_devices_byte = (num_devices_byte - 1) / BT_ADDR_LEN;
	// equivalent statements but more efficient
	num_devices_byte /= BT_ADDR_LEN;

	*num_devices = num_devices_byte;

	uint8_t num_connected_byte;
	status = read_exact(sock, &num_connected_byte, 1);
	if (status != 1) {
		return status ? status : 1;
	}
	*connected = num_connected_byte;

	size_t i;
	for (i = 0; i < num_devices_byte; ++i) {
		status = read_exact(sock, &addresses[i].b, BT_ADDR_LEN);
		if (status != BT_ADDR_LEN) {
			return status ? status : 1;
		}
	}

	return 0;
}

int connect_device(int sock, bdaddr_t address) {
	static uint8_t send[11] = { 0x04, 0x01, 0x05, BT_ADDR_LEN + 1, 0x00 };
	static uint8_t ack[10] = { 0x04, 0x01, 0x07, BT_ADDR_LEN };
	memcpy(&send[5], &address.b, BT_ADDR_LEN);
	memcpy(&ack[4], &address.b, BT_ADDR_LEN);
	return write_check(sock, send, sizeof(send), ack, sizeof(ack));
}

int disconnect_device(int sock, bdaddr_t address) {
	static uint8_t send[10] = { 0x04, 0x02, 0x05, BT_ADDR_LEN };
	static uint8_t ack[10] = { 0x04, 0x02, 0x07, BT_ADDR_LEN };
	memcpy(&send[4], &address.b, BT_ADDR_LEN);
	memcpy(&ack[4], &address.b, BT_ADDR_LEN);
	return write_check(sock, send, sizeof(send), ack, sizeof(ack));
}

int remove_device(int sock, bdaddr_t address) {
	static uint8_t send[10] = { 0x04, 0x03, 0x05, BT_ADDR_LEN };
	static uint8_t ack[10] = { 0x04, 0x03, 0x06, BT_ADDR_LEN };
	memcpy(&send[4], &address.b, BT_ADDR_LEN);
	memcpy(&ack[4], &address.b, BT_ADDR_LEN);
	return write_check(sock, send, sizeof(send), ack, sizeof(ack));
}
