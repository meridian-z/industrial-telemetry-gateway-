package tcp

import (
	"encoding/binary"
	"fmt"
	"io"
)

const (
	headerSize     = 4         // 4 字节 Length
	maxPayloadSize = 64 * 1024 // 上限 64kb
)

func WriteFrame(w io.Writer, payload []byte) error {
	if len(payload) > maxPayloadSize || len(payload) == 0 {
		return fmt.Errorf("WriteFrame: invalid payload length %d (allowed 1..%d)", len(payload), maxPayloadSize)
	}
	buf := make([]byte, headerSize+len(payload))
	binary.BigEndian.PutUint32(buf[:headerSize], uint32(len(payload)))
	copy(buf[headerSize:], payload)
	if _, err := w.Write(buf); err != nil {
		return fmt.Errorf("WriteFrame: %w", err)
	}
	return nil
}

func ReadFrame(r io.Reader) ([]byte, error) {
	var header [headerSize]byte
	if _, err := io.ReadFull(r, header[:]); err != nil {
		return nil, fmt.Errorf("ReadFrame: %w", err)
	}
	length := binary.BigEndian.Uint32(header[:4])
	if length == 0 || length > maxPayloadSize {
		return nil, fmt.Errorf("ReadFrame: invalid payload length %d (allowed 1..%d)", length, maxPayloadSize)
	}
	payload := make([]byte, length)
	if _, err := io.ReadFull(r, payload); err != nil {
		return nil, fmt.Errorf("ReadFrame: %w", err)
	}
	return payload, nil
}
