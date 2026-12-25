<?php
/* What the demo's internet goes through.
 *
 * A web page may not read other sites, so the demo asks this file, and this
 * file asks the site. It is not a way onto the internet for anybody else:
 *
 *  - it only knows the sites in SITES. Add one, and it opens in the demo;
 *  - it only fetches. Nothing is sent, and no cookies go either way;
 *  - only Orvix's own page can use it, and only so much at a time;
 *  - what it hands back cannot run as a page of this site, wherever it came
 *    from and whoever opens it.
 *
 * The answer is the site's, with what it said about it in X-Relay-*. If it is
 * the relay that says no, there is X-Relay-Why instead.
 */
const SITES = [                 // and everything in front of them: en.wikipedia.org
    'wikipedia.org',
    'wikimedia.org',            // the pictures of Wikipedia
    'bennettholland.com',
    'example.com',
];
const BYTES = 3 << 20;          // the longest answer
const SECONDS = 12;
const MINUTE = 150;             // for one visitor. A page with its pictures is about 40
const DAY = 2500;
const DAY_ALL = 30000;          // for everybody together

header('Content-Type: application/octet-stream');
header('X-Content-Type-Options: nosniff');
header("Content-Security-Policy: sandbox; default-src 'none'");
header('Content-Disposition: attachment; filename="relay.bin"');
header('Cache-Control: no-store');
header('X-Robots-Tag: noindex');

function no(int $status, string $why): never
{
    http_response_code($status);
    header('X-Relay-Why: ' . $why);
    exit;
}

/* A page of another site cannot send this header, as nothing here says that it
 * may. */
if (($_SERVER['REQUEST_METHOD'] ?? '') !== 'GET' || ($_SERVER['HTTP_X_ORVIX'] ?? '') !== '1' ||
    ($_SERVER['HTTP_SEC_FETCH_SITE'] ?? 'same-origin') !== 'same-origin') {
    no(403, 'page');
}

$ask = $_GET['u'] ?? '';
if (!is_string($ask) || strlen($ask) > 2000 ||
    !preg_match('~^https://([a-z0-9-]+(?:\.[a-z0-9-]+)+)(/[\x21\x24-\x3b\x3d\x3f-\x5b\x5d\x5f\x61-\x7a\x7c\x7e%]*)?$~D', $ask, $m)) {
    no(400, 'address');
}
[$host, $path] = [$m[1], $m[2] ?? '/'];
$known = false;
foreach (SITES as $s) {
    $known = $known || $host === $s || str_ends_with($host, '.' . $s);
}
if (!$known) {
    no(403, 'site');
}

/* How much has been asked for. The visitor is a number that means nothing the
 * next day, and no address is written down. */
function within_limits(): bool
{
    $dir = sys_get_temp_dir() . '/orvix-relay-' . substr(hash('sha256', __DIR__), 0, 12);
    if (!is_dir($dir) && !@mkdir($dir, 0700) && !is_dir($dir)) {
        return false;
    }
    $f = @fopen($dir . '/count.json', 'c+');
    if (!$f || !flock($f, LOCK_EX)) {
        return false;
    }
    $c = json_decode(stream_get_contents($f) ?: '', true);
    $day = gmdate('Y-m-d');
    $now = intdiv(time(), 60);
    if (!is_array($c) || ($c['day'] ?? '') !== $day) {
        $c = ['day' => $day, 'salt' => bin2hex(random_bytes(16)), 'all' => 0, 'who' => []];
    }
    /* Only the last of these is from the server in front. The others are
     * whatever the visitor would like to be. */
    $via = explode(',', $_SERVER['HTTP_X_FORWARDED_FOR'] ?? '');
    $who = substr(hash_hmac('sha256', ($_SERVER['REMOTE_ADDR'] ?? '') . '|' .
        trim(end($via)), $c['salt']), 0, 16);
    [$min, $inmin, $inday] = $c['who'][$who] ?? [$now, 0, 0];
    if ($min !== $now) {
        [$min, $inmin] = [$now, 0];
    }
    $ok = $inmin < MINUTE && $inday < DAY && $c['all'] < DAY_ALL;
    if ($ok) {
        $c['who'][$who] = [$min, $inmin + 1, $inday + 1];
        $c['all']++;
        rewind($f);
        ftruncate($f, 0);
        fwrite($f, json_encode($c));
    }
    fclose($f);
    return $ok;
}
if (!within_limits()) {
    no(429, 'much');
}

$body = '';
$head = [];
$long = false;
$picture = str_contains($_SERVER['HTTP_ACCEPT'] ?? '', 'image/png');
$c = curl_init("https://$host$path");
curl_setopt_array($c, [
    CURLOPT_PROTOCOLS => CURLPROTO_HTTPS,
    CURLOPT_FOLLOWLOCATION => false,    // Orvix follows, and asks here again
    CURLOPT_CONNECTTIMEOUT => 6,
    CURLOPT_TIMEOUT => SECONDS,
    CURLOPT_ENCODING => '',
    CURLOPT_USERAGENT => 'OrvixDemoRelay/1.0',
    CURLOPT_HTTPHEADER => ['Accept: ' . ($picture ?
        'image/webp, image/png, image/jpeg, image/gif, image/svg+xml, image/*;q=0.5' :
        'text/html, application/xhtml+xml, text/plain;q=0.9, image/*;q=0.8, */*;q=0.5')],
    CURLOPT_HEADERFUNCTION => function ($c, string $l) use (&$head): int {
        if (str_starts_with($l, 'HTTP/')) {
            $head = [];
        } elseif (str_contains($l, ':')) {
            [$k, $v] = explode(':', $l, 2);
            $head[strtolower(trim($k))] = trim($v);
        }
        return strlen($l);
    },
    CURLOPT_WRITEFUNCTION => function ($c, string $d) use (&$body, &$long): int {
        if (strlen($body) + strlen($d) > BYTES) {
            $long = true;
            return 0;
        }
        $body .= $d;
        return strlen($d);
    },
]);
$ok = curl_exec($c);
if ($long) {
    no(502, 'long');
}
if (!$ok) {
    no(502, curl_errno($c) === CURLE_OPERATION_TIMEDOUT ? 'slow' : 'down');
}

header('X-Relay-Status: ' . curl_getinfo($c, CURLINFO_RESPONSE_CODE));
foreach (['content-type' => 'Type', 'location' => 'Location', 'content-disposition' => 'File'] as $k => $n) {
    if (isset($head[$k]) && strlen($head[$k]) < 2000) {
        header("X-Relay-$n: " . $head[$k]);
    }
}
header('Content-Length: ' . strlen($body));
echo $body;
