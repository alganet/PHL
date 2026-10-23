--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A file every creating door makes is 0666 & ~umask, as php's plain-files wrapper makes it, and the error_log directive's destination is 0644 & ~umask, as php's logger opens it
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip a POSIX permission mask'); ?>
--FILE--
<?php
$d = sys_get_temp_dir() . '/phl_new_file_mode_' . getmypid();
@mkdir($d);
$mode = function ($p) { clearstatcache(); return sprintf('%04o', fileperms($p) & 0777); };
$saved = umask();
foreach ([0, 022, 027] as $mask) {
    umask($mask);
    printf("umask %04o\n", $mask);
    $doors = [
        'file_put_contents' => function ($p) { file_put_contents($p, 'x'); },
        'fopen w' => function ($p) { fclose(fopen($p, 'w')); },
        'fopen a' => function ($p) { fclose(fopen($p, 'a')); },
        'fopen x' => function ($p) { fclose(fopen($p, 'x')); },
        'fopen c+' => function ($p) { fclose(fopen($p, 'c+')); },
        'SplFileObject w' => function ($p) { new SplFileObject($p, 'w'); },
        'copy' => function ($p) { copy(__FILE__, $p); },
        'touch' => function ($p) { touch($p); },
        'error_log type 3' => function ($p) { error_log("m", 3, $p); },
        'error_log directive' => function ($p) { $o = ini_set('error_log', $p); error_log("m"); ini_set('error_log', $o); },
        'proc_open file w' => function ($p) { proc_close(proc_open('echo x', [1 => ['file', $p, 'w']], $pipes)); },
        'proc_open file a' => function ($p) { proc_close(proc_open('echo x', [1 => ['file', $p, 'a']], $pipes)); },
    ];
    foreach ($doors as $name => $make) {
        $p = "$d/f";
        @unlink($p);
        $make($p);
        printf("  %-20s %s\n", $name, $mode($p));
        unlink($p);
    }
    mkdir("$d/sub");
    printf("  %-20s %s\n", 'mkdir', $mode("$d/sub"));
    rmdir("$d/sub");
}
umask($saved);
rmdir($d);
--EXPECT--
umask 0000
  file_put_contents    0666
  fopen w              0666
  fopen a              0666
  fopen x              0666
  fopen c+             0666
  SplFileObject w      0666
  copy                 0666
  touch                0666
  error_log type 3     0666
  error_log directive  0644
  proc_open file w     0666
  proc_open file a     0666
  mkdir                0777
umask 0022
  file_put_contents    0644
  fopen w              0644
  fopen a              0644
  fopen x              0644
  fopen c+             0644
  SplFileObject w      0644
  copy                 0644
  touch                0644
  error_log type 3     0644
  error_log directive  0644
  proc_open file w     0644
  proc_open file a     0644
  mkdir                0755
umask 0027
  file_put_contents    0640
  fopen w              0640
  fopen a              0640
  fopen x              0640
  fopen c+             0640
  SplFileObject w      0640
  copy                 0640
  touch                0640
  error_log type 3     0640
  error_log directive  0640
  proc_open file w     0640
  proc_open file a     0640
  mkdir                0750
