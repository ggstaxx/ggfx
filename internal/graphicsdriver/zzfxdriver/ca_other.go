//go:build (windows || (linux && !android)) && (amd64 || arm64)

package zzfxdriver

func caTransactionBegin() bool {
	return false
}

func caTransactionEnd(bool) {}

func withCATransaction(fn func()) bool {
	fn()
	return false
}
