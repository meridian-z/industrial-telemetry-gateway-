package tcp

import (
	"bytes"
	"encoding/binary"
	"errors"
	"io"
	"testing"
)

func TestFrameCodec_RoundTrip(t *testing.T) {
	cases := []struct {
		name    string
		payload []byte
	}{
		{
			name:    "json_envelope",
			payload: []byte(`{"version":1,"msg_type":"NODE_HEARTBEAT","node_id":2,"seq":42}`),
		},
		{
			name:    "single_byte",
			payload: []byte("x"),
		},
		{
			name:    "exact_max_64kb",
			payload: bytes.Repeat([]byte("a"), maxPayloadSize),
		},
	}

	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			var buf bytes.Buffer
			if err := WriteFrame(&buf, tc.payload); err != nil {
				t.Fatalf("WriteFrame failed: %v", err)
			}

			// 校验线缆格式：4 字节大端长度 + 原始载荷
			raw := buf.Bytes()
			if len(raw) != headerSize+len(tc.payload) {
				t.Fatalf("wire length = %d, want %d", len(raw), headerSize+len(tc.payload))
			}
			gotLen := binary.BigEndian.Uint32(raw[:headerSize])
			if gotLen != uint32(len(tc.payload)) {
				t.Fatalf("header big-endian length = %d, want %d", gotLen, len(tc.payload))
			}

			got, err := ReadFrame(&buf)
			if err != nil {
				t.Fatalf("ReadFrame failed: %v", err)
			}
			if !bytes.Equal(got, tc.payload) {
				t.Fatalf("payload mismatch: got %d bytes, want %d bytes", len(got), len(tc.payload))
			}
		})
	}
}

func TestFrameCodec_StickyPackets(t *testing.T) {
	var buf bytes.Buffer
	frame1 := []byte(`{"version":1,"msg_type":"IMU_ATTITUDE","seq":1}`)
	frame2 := []byte(`{"version":1,"msg_type":"ULTRASONIC_ALERT","seq":2}`)

	// 连续写入两帧，模拟 TCP 粘包
	if err := WriteFrame(&buf, frame1); err != nil {
		t.Fatalf("WriteFrame(frame1) failed: %v", err)
	}
	if err := WriteFrame(&buf, frame2); err != nil {
		t.Fatalf("WriteFrame(frame2) failed: %v", err)
	}

	got1, err := ReadFrame(&buf)
	if err != nil {
		t.Fatalf("ReadFrame #1 failed: %v", err)
	}
	if !bytes.Equal(got1, frame1) {
		t.Fatalf("frame #1 = %q, want %q", got1, frame1)
	}

	got2, err := ReadFrame(&buf)
	if err != nil {
		t.Fatalf("ReadFrame #2 failed: %v", err)
	}
	if !bytes.Equal(got2, frame2) {
		t.Fatalf("frame #2 = %q, want %q", got2, frame2)
	}

	// 读完两帧后流已空，再读应返回 io.EOF
	if _, err := ReadFrame(&buf); !errors.Is(err, io.EOF) {
		t.Fatalf("ReadFrame after drain: got err=%v, want io.EOF", err)
	}
}

func TestFrameCodec_TruncatedHalfPacket(t *testing.T) {
	t.Run("truncated_header", func(t *testing.T) {
		// 帧头不足 4 字节（只有 2 字节）
		buf := bytes.NewBuffer([]byte{0x00, 0x01})
		if _, err := ReadFrame(buf); !errors.Is(err, io.ErrUnexpectedEOF) {
			t.Fatalf("got err=%v, want io.ErrUnexpectedEOF", err)
		}
	})

	t.Run("truncated_payload", func(t *testing.T) {
		// 写入完整帧后截掉末尾 3 字节，模拟半包断线
		var full bytes.Buffer
		if err := WriteFrame(&full, []byte(`{"msg_type":"CMD_ACK"}`)); err != nil {
			t.Fatalf("WriteFrame failed: %v", err)
		}
		truncated := bytes.NewBuffer(full.Bytes()[:full.Len()-3])
		if _, err := ReadFrame(truncated); !errors.Is(err, io.ErrUnexpectedEOF) {
			t.Fatalf("got err=%v, want io.ErrUnexpectedEOF", err)
		}
	})
}

func TestFrameCodec_EmptyStreamEOF(t *testing.T) {
	var buf bytes.Buffer
	_, err := ReadFrame(&buf)
	if !errors.Is(err, io.EOF) {
		t.Fatalf("ReadFrame on empty stream: got err=%v, want io.EOF", err)
	}
}

func TestFrameCodec_InvalidLengthRejected(t *testing.T) {
	t.Run("write_zero_length", func(t *testing.T) {
		var buf bytes.Buffer
		if err := WriteFrame(&buf, nil); err == nil {
			t.Fatal("WriteFrame(nil) succeeded, want error")
		}
		if err := WriteFrame(&buf, []byte{}); err == nil {
			t.Fatal("WriteFrame(empty) succeeded, want error")
		}
	})

	t.Run("write_over_64kb", func(t *testing.T) {
		var buf bytes.Buffer
		oversized := make([]byte, maxPayloadSize+1)
		if err := WriteFrame(&buf, oversized); err == nil {
			t.Fatal("WriteFrame(64KB+1) succeeded, want error")
		}
	})

	t.Run("read_zero_length_header", func(t *testing.T) {
		var header [headerSize]byte
		binary.BigEndian.PutUint32(header[:], 0)
		if _, err := ReadFrame(bytes.NewReader(header[:])); err == nil {
			t.Fatal("ReadFrame(len=0) succeeded, want error")
		}
	})

	t.Run("read_over_64kb_header", func(t *testing.T) {
		var header [headerSize]byte
		binary.BigEndian.PutUint32(header[:], maxPayloadSize+1)
		if _, err := ReadFrame(bytes.NewReader(header[:])); err == nil {
			t.Fatal("ReadFrame(len=64KB+1) succeeded, want error")
		}
	})
}
