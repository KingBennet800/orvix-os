/* The Orvix wallpaper, from the same seven curves as kernel/wall.c, drawn in
 * separate planes so that windows can stand between the folds. */
(function () {
  var F = [ /* y, rise, a1, a2, f1, p1, f2, p2, base, rim, glow */
    [420, 560, 70, 24, 34000, 6000, 24464, 20000, 10, 60, 22000],
    [600, 600, 84, 26, 36000, 12000, 14464, 4000, 14, 104, 30000],
    [735, 560, 90, 22, 38000, 17000, 20464, 30000, 12, 150, 36000],
    [850, 500, 88, 26, 40000, 23000, 10464, 12000, 16, 232, 40000],
    [950, 430, 84, 20, 42000, 29000, 24464, 44000, 10, 128, 46000],
    [1040, 350, 76, 22, 44000, 36000, 18464, 26000, 12, 84, 52000],
    [1120, 260, 66, 18, 46000, 43000, 26464, 10000, 7, 50, 58000]];
  var VS = 'attribute vec2 a;void main(){gl_Position=vec4(a,0.,1.);}';
  function fs(lo, hi, sky) {
    var s = 'precision highp float;uniform vec2 R;uniform float T,L,S0,S1;uniform vec2 P;uniform vec3 A;uniform float O[7];' +
      'const float W=6.2831853;' +
      'vec3 lut(float v){vec3 f=vec3(.047,.047,.059);vec3 m=mix(f,A,.38),t=mix(A,vec3(1.),.1);v*=255.;' +
      'return v<110.?mix(f,m,v/110.):mix(m,t,(v-110.)/145.);}' +
      'float cr(float t,float y,float r,float a1,float a2,float f1,float p1,float f2,float p2,float o){' +
      'return y-r*t+a1*sin(W*(t*f1+p1+T*.0050))+a2*sin(W*(t*f2+p2-T*.0085))+o;}' +
      'float li(float d,float t,float b,float r,float g){float n=1.-clamp(d/.34,0.,1.);' +
      'float l=(560.+464.*sin(W*(t*.8203+g+T*.011)))/1024.;float q=(t-P.x)*3.4;l+=P.y*.55*exp(-q*q);' +
      'return b+r*l*n*n*n*L;}' +
      'void main(){float y=1.-gl_FragCoord.y/R.y,x=gl_FragCoord.x/R.x,t=S0+x*(S1-S0),px=1./R.y,c,v,a;vec4 o=' +
      (sky ? 'vec4(lut((6.+(1.-y)*10.)/255.),1.)' : 'vec4(0.)') + ';';
    for (var k = lo; k <= hi; k++) {
      var f = F[k], n = function (v, d) { return (v / d).toFixed(5); };
      s += 'c=cr(t,' + [n(f[0], 1e3), n(f[1], 1e3), n(f[2], 1e3), n(f[3], 1e3), n(f[4], 65536), n(f[5], 65536), n(f[6], 65536), n(f[7], 65536)].join(',') +
        ',O[' + k + ']);a=clamp((y-c)/px*.7+.5,0.,1.);if(a>0.){v=li(max(y-c,0.),t,' + n(f[8], 255) + ',' + n(f[9], 255) + ',' + n(f[10], 65536) +
        ');o=mix(o,vec4(lut(v),1.),a);}';
    }
    /* the dither keeps the dark end from banding */
    return s + 'float h=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453);o.rgb+=(h-.5)/200.*o.a;gl_FragColor=o;}';
  }
  function Folds(cv, lo, hi, sky) {
    var gl = cv.getContext('webgl', { alpha: true, premultipliedAlpha: true, antialias: false, powerPreference: 'low-power' });
    if (!gl) return null;
    var p = gl.createProgram();
    [[gl.VERTEX_SHADER, VS], [gl.FRAGMENT_SHADER, fs(lo, hi, sky)]].forEach(function (x) {
      var s = gl.createShader(x[0]); gl.shaderSource(s, x[1]); gl.compileShader(s); gl.attachShader(p, s);
    });
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return null;
    gl.useProgram(p);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0); gl.bindAttribLocation(p, 0, 'a'); gl.vertexAttribPointer(gl.getAttribLocation(p, 'a'), 2, gl.FLOAT, false, 0, 0);
    var u = {}; ['R', 'T', 'L', 'S0', 'S1', 'P', 'A', 'O'].forEach(function (n) { u[n] = gl.getUniformLocation(p, n); });
    return {
      draw: function (o) {
        var d = Math.min(window.devicePixelRatio || 1, 1.5) * Folds.fine, w = Math.round(cv.clientWidth * d), h = Math.round(cv.clientHeight * d);
        if (!w || !h) return;
        if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; gl.viewport(0, 0, w, h); }
        /* A tall screen shows a slice of the picture, not a squeezed one. */
        var span = Math.min(1, w / h / 1.5), s0 = (1 - span) * 0.62;
        gl.uniform2f(u.R, w, h); gl.uniform1f(u.T, o.t); gl.uniform1f(u.L, o.light);
        gl.uniform1f(u.S0, s0); gl.uniform1f(u.S1, s0 + span);
        gl.uniform2f(u.P, s0 + o.px * span, o.glow); gl.uniform3fv(u.A, o.accent); gl.uniform1fv(u.O, o.off);
        gl.drawArrays(gl.TRIANGLES, 0, 3);
      }
    };
  }
  Folds.fine = 1;
  window.OrvixFolds = Folds;
})();
