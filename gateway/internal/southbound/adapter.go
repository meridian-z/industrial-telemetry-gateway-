package southbound

import (
	"context"
	"industrial-telemetry-gateway/gateway/internal/model"
)

type Adapter interface {
	Run(ctx context.Context)
	HandleCommand(env model.Envelope)
}
