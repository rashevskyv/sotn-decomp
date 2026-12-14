module github.com/xeeynamo/sotn-decomp/tools/datamaker

go 1.24.0

require (
	github.com/xeeynamo/sotn-decomp/tools/sotn-assets v0.0.0
	github.com/xeeynamo/sotn-decomp/tools/sotn-disk v0.0.0
)

require (
	github.com/andybalholm/brotli v1.1.1 // indirect
	github.com/bodgit/plumbing v1.3.0 // indirect
	github.com/bodgit/windows v1.0.1 // indirect
	github.com/goccy/go-yaml v1.18.0 // indirect
	github.com/hashicorp/golang-lru/v2 v2.0.7 // indirect
	github.com/icza/bitio v1.1.0 // indirect
	github.com/mewkiz/pkg v0.0.0-20250417130911-3f050ff8c56d // indirect
	github.com/mewpkg/term v0.0.0-20241026122259-37a80af23985 // indirect
	github.com/pierrec/lz4/v4 v4.1.22 // indirect
	github.com/spf13/afero v1.11.0 // indirect
	go4.org v0.0.0-20200411211856-f5505b9728dd // indirect
	golang.org/x/exp v0.0.0-20250620022241-b7579e27df2b // indirect
	golang.org/x/sync v0.16.0 // indirect
)

require (
	github.com/bodgit/sevenzip v1.6.1
	github.com/klauspost/compress v1.18.0
	github.com/mewkiz/flac v1.0.13
	github.com/nwaples/rardecode/v2 v2.2.0
	github.com/ulikunitz/xz v0.5.15
	golang.org/x/text v0.28.0 // indirect
)

replace (
	github.com/xeeynamo/sotn-decomp/tools/sotn-assets => ../sotn-assets
	github.com/xeeynamo/sotn-decomp/tools/sotn-disk => ../sotn-disk
)
