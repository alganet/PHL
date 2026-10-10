--TEST--
buildFromIterator() under a base directory, and buildFromDirectory()
--SKIPIF--
<?php
/* the permission bits and path spellings pinned here are POSIX's */
if (PHP_OS_FAMILY === 'Windows') {
    die("skip POSIX permission bits and paths\n");
}
?>
--FILE--
<?php
/* With a base directory the entry is the file's path past it and the key is
 * never read; the base is expanded but a string value is compared as given.
 * An SplFileInfo value needs a base. A directory iterator's directories are
 * skipped, any other directory becomes an empty file, and every entry takes
 * its source's permission bits. buildFromDirectory() is that walk over a
 * RecursiveDirectoryIterator, filtered by a pattern when there is one. */
$dir = sys_get_temp_dir() . '/phl_phar_bfd_' . getmypid();
@mkdir("$dir/src/sub/deep", 0777, true);
@mkdir("$dir/src/empty");
$real = realpath($dir);
$show = function ($s) use ($real, $dir) {
    return str_replace([$real, $dir], '<dir>', (string)$s);
};
file_put_contents("$dir/src/a.txt", "A");
file_put_contents("$dir/src/sub/b.php", "<?php B");
file_put_contents("$dir/src/sub/deep/c.txt", "CC");
chmod("$dir/src/a.txt", 0640);
chmod("$dir/src/sub/b.php", 0755);
chmod("$dir/src/sub/deep/c.txt", 0604);
chmod("$dir/src/sub/deep", 0750);
chmod("$dir/src/sub", 0751);
chmod("$dir/src/empty", 0700);
$src = "$dir/src";
$n = 0;
$run = function ($label, $fn) use ($dir, $show, &$n) {
    echo "-- $label\n";
    $file = "$dir/o" . (++$n) . ".tar";
    $p = new PharData($file);
    try {
        $r = $fn($p);
        ksort($r);
        foreach ($r as $k => $v) {
            echo "  ", var_export($k, true), " => ", $show($v), "\n";
        }
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $show($e->getMessage()), "\n";
    }
    unset($p);
    if (!file_exists($file)) {
        echo "  (no file)\n";
        return;
    }
    /* The tar headers themselves: name, mode, size. */
    $t = file_get_contents($file);
    $rows = [];
    for ($o = 0; $o + 512 <= strlen($t); $o += 512) {
        $name = rtrim(substr($t, $o, 100), "\0");
        if ($name === '') {
            break;
        }
        $size = octdec(rtrim(substr($t, $o + 124, 12), "\0 "));
        $rows[$name] = sprintf("  %s %s %d %s", $name, rtrim(substr($t, $o + 100, 8), "\0 "), $size,
            var_export(substr($t, $o + 512, $size), true));
        $o += (int)ceil($size / 512) * 512;
    }
    ksort($rows);
    echo implode("\n", $rows), "\n";
};
$rdi = fn($flags = 0) => new RecursiveDirectoryIterator($src, FilesystemIterator::SKIP_DOTS | $flags);

$run('string values', fn($p) => $p->buildFromIterator(new ArrayIterator(['ignored' => "$src/a.txt", 'too' => "$src/sub/b.php"]), $src));
$run('a base with a trailing slash', fn($p) => $p->buildFromIterator(new ArrayIterator(["$src/a.txt"]), "$src/"));
$run('a base with ..', fn($p) => $p->buildFromIterator(new ArrayIterator(["$src/a.txt"]), "$src/sub/.."));
$run('the base itself', fn($p) => $p->buildFromIterator(new ArrayIterator([$src, "$src/a.txt"]), $src));
$run('a directory value', fn($p) => $p->buildFromIterator(new ArrayIterator(['d' => "$src/sub/deep"])));
$run('SplFileInfo leaves', fn($p) => $p->buildFromIterator(new RecursiveIteratorIterator($rdi()), $src));
$run('the iterator itself', fn($p) => $p->buildFromIterator(new RecursiveIteratorIterator($rdi(FilesystemIterator::CURRENT_AS_SELF)), $src));
$run('SplFileInfo with directories', fn($p) => $p->buildFromIterator(new RecursiveIteratorIterator($rdi(), RecursiveIteratorIterator::SELF_FIRST), $src));
$run('the iterator with directories', fn($p) => $p->buildFromIterator(new RecursiveIteratorIterator($rdi(FilesystemIterator::CURRENT_AS_SELF), RecursiveIteratorIterator::SELF_FIRST), $src));
$run('a plain SplFileInfo', fn($p) => $p->buildFromIterator(new ArrayIterator([new SplFileInfo("$src/sub/b.php")]), $src));
$run('a stream keeps its key', fn($p) => $p->buildFromIterator(new ArrayIterator(['s' => fopen("$src/a.txt", 'r')]), $src));
$run('outside the base', fn($p) => $p->buildFromIterator(new ArrayIterator(["$src/a.txt"]), "$dir/other"));
$run('a base that is only a prefix', fn($p) => $p->buildFromIterator(new ArrayIterator(["$src/a.txt"]), "$dir/sr"));
$run('a relative value, a relative base', function ($p) use ($dir) {
    chdir($dir);
    return $p->buildFromIterator(new ArrayIterator(['src/a.txt']), 'src');
});

echo "== buildFromDirectory\n";
$run('the whole tree', fn($p) => $p->buildFromDirectory($src));
$run('a trailing slash', fn($p) => $p->buildFromDirectory("$src/"));
$run('a pattern', fn($p) => $p->buildFromDirectory($src, '/\.txt$/'));
$run('an empty pattern', fn($p) => $p->buildFromDirectory($src, ''));
$run('a pattern nothing matches', fn($p) => $p->buildFromDirectory($src, '/\.none$/'));
$run('a relative directory', function ($p) use ($dir) {
    chdir($dir);
    return $p->buildFromDirectory('src/sub');
});
$run('a missing directory', fn($p) => $p->buildFromDirectory("$dir/nope"));
$run('a bad pattern', fn($p) => $p->buildFromDirectory($src, 'abc'));
$run('a NUL byte', fn($p) => $p->buildFromDirectory("$src\0x"));
$run('no argument', fn($p) => $p->buildFromDirectory());
chdir(sys_get_temp_dir());
system('rm -rf ' . escapeshellarg($dir));
?>
--EXPECT--
-- string values
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
-- a base with a trailing slash
  'a.txt' => <dir>/src/a.txt
  a.txt 0000640 1 'A'
-- a base with ..
  'a.txt' => <dir>/src/a.txt
  a.txt 0000640 1 'A'
-- the base itself
  'a.txt' => <dir>/src/a.txt
  a.txt 0000640 1 'A'
-- a directory value
  'd' => <dir>/src/sub/deep
  d 0000750 0 ''
-- SplFileInfo leaves
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- the iterator itself
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- SplFileInfo with directories
  'a.txt' => <dir>/src/a.txt
  'empty' => <dir>/src/empty
  'sub' => <dir>/src/sub
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep' => <dir>/src/sub/deep
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  empty 0000700 0 ''
  sub 0000751 0 ''
  sub/b.php 0000755 7 '<?php B'
  sub/deep 0000750 0 ''
  sub/deep/c.txt 0000604 2 'CC'
-- the iterator with directories
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- a plain SplFileInfo
  'sub/b.php' => <dir>/src/sub/b.php
  sub/b.php 0000755 7 '<?php B'
-- a stream keeps its key
  's' => [stream]
  s 0000640 1 'A'
-- outside the base
  UnexpectedValueException: Iterator ArrayIterator returned a path "<dir>/src/a.txt" that is not in the base directory "<dir>/other"
  (no file)
-- a base that is only a prefix
  UnexpectedValueException: Iterator ArrayIterator returned a path "<dir>/src/a.txt" that is not in the base directory "<dir>/sr"
  (no file)
-- a relative value, a relative base
  UnexpectedValueException: Iterator ArrayIterator returned a path "src/a.txt" that is not in the base directory "<dir>/src"
  (no file)
== buildFromDirectory
-- the whole tree
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- a trailing slash
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- a pattern
  'a.txt' => <dir>/src/a.txt
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/deep/c.txt 0000604 2 'CC'
-- an empty pattern
  'a.txt' => <dir>/src/a.txt
  'sub/b.php' => <dir>/src/sub/b.php
  'sub/deep/c.txt' => <dir>/src/sub/deep/c.txt
  a.txt 0000640 1 'A'
  sub/b.php 0000755 7 '<?php B'
  sub/deep/c.txt 0000604 2 'CC'
-- a pattern nothing matches
  (no file)
-- a relative directory
  'b.php' => <dir>/src/sub/b.php
  'deep/c.txt' => <dir>/src/sub/deep/c.txt
  b.php 0000755 7 '<?php B'
  deep/c.txt 0000604 2 'CC'
-- a missing directory
  UnexpectedValueException: RecursiveDirectoryIterator::__construct(<dir>/nope): Failed to open directory: No such file or directory
  (no file)
-- a bad pattern
  InvalidArgumentException: RegexIterator::__construct(): Delimiter must not be alphanumeric, backslash, or NUL byte
  (no file)
-- a NUL byte
  ValueError: PharData::buildFromDirectory(): Argument #1 ($directory) must not contain any null bytes
  (no file)
-- no argument
  ArgumentCountError: PharData::buildFromDirectory() expects at least 1 argument, 0 given
  (no file)
