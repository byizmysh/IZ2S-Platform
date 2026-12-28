# Switch 2 USB support

The two unmodified files in this directory are from [libounce at 00c83479](https://github.com/ouncebrew/libounce/tree/00c83479fa023404d71736eaa9afe95fbfc303e8/nx/source/services).
The launcher builds this unit with the Switch 2 target. It requests only the interface setup event, without the two legacy control completion events. It also selects the Switch 2 endpoint and configuration commands. The remainder of the SDK is unchanged. See [LICENSE.md](LICENSE.md).
