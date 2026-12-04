module github.com/xeeynamo/sotn-decomp/tools/datamaker

go 1.24.0

require (
	github.com/xeeynamo/sotn-decomp/tools/sotn-assets v0.0.0
	github.com/xeeynamo/sotn-decomp/tools/sotn-disk v0.0.0
)

replace (
	github.com/xeeynamo/sotn-decomp/tools/sotn-assets => ../sotn-assets
	github.com/xeeynamo/sotn-decomp/tools/sotn-disk => ../sotn-disk
)
