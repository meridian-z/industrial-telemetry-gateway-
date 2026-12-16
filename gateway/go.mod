module industrial-telemetry-gateway/gateway

go 1.26.0

// Dependencies will be added in Stage 2 when implementing southbound/northbound
// modules, e.g.:
//   - go.bug.st/serial             (UART / RS-485 / STM32 serial bridge)
//   - modernc.org/sqlite           (CGO-free SQLite WAL offline store-and-forward)
//   - google.golang.org/grpc       (Northbound gRPC streaming & control API)
//   - google.golang.org/protobuf   (Protobuf serialization for proto/v1)
//   - gopkg.in/yaml.v3             (Gateway configuration loader)

require (
	google.golang.org/grpc v1.86.0
	google.golang.org/protobuf v1.36.12
)

require (
	golang.org/x/net v0.60.0 // indirect
	golang.org/x/sys v0.48.0 // indirect
	golang.org/x/text v0.42.0 // indirect
	google.golang.org/genproto/googleapis/rpc v0.0.0-20260921155816-b14227669459 // indirect
)
