# Third-Party Notices

This repository references the following third-party material. It retains its
own attribution and license terms.

## MEMWATCH

- Not redistributed with the project: `src/memwatch.c` and `src/memwatch.h`
  are placeholders unless you replace them with the original files.
- Author: Johan Lindh
- License notice in the original source: GNU General Public License, version 2 or later
- Source: <https://github.com/linkdata/memwatch>
- Use: optional `memwatch` build target only; download the two files into
  `src/` to use it. Binaries from the `dev` and `release` builds do not
  contain MEMWATCH.

## MD5

- Files: `src/md5.c`, `src/md5.h`
- Origin: derived from the RSA Data Security, Inc. MD5 Message-Digest
  Algorithm and condensed into the implementation used by ISO Tool.
- Attribution: the implementation is derived from the RSA Data Security, Inc.
  MD5 Message-Digest Algorithm. The original copyright and license terms are
  in [RFC 1321, Appendix A.3](https://www.rfc-editor.org/rfc/rfc1321#appendix-A.3).
  Retain the attribution when redistributing the sources or binaries.
- Use: reporting MD5 hashes for image integrity checks; not intended for
  security-sensitive cryptographic use.
