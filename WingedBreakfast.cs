// Winged Breakfast screensaver for Windows.
// Built by Build-WingedBreakfast.ps1 with the .NET Framework C# compiler (C# 5 syntax only).
//
//   WingedBreakfast.scr /s            run full screen on every monitor
//   WingedBreakfast.scr /c            settings dialog (also the default with no arguments)
//   WingedBreakfast.scr /p <hwnd>     preview inside the Screen Saver Settings box
//   WingedBreakfast.scr /w            run in a resizable window (Esc closes)
//   WingedBreakfast.scr /bench W H out.png   render offscreen, save a frame and timings

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using Microsoft.Win32;

namespace WingedBreakfast
{
    static class Settings
    {
        const string KeyPath = @"Software\WingedBreakfastScreensaver";
        public const int SpeedMin = 25, SpeedMax = 300, CountMax = 30;
        public static int Speed = 100;      // percent
        public static int Toasters = 8;     // per monitor
        public static int Toast = 7;        // per monitor

        static int Clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

        static int Read(RegistryKey k, string name, int fallback)
        {
            object o = k.GetValue(name);
            return o is int ? (int)o : fallback;
        }

        public static void Load()
        {
            try
            {
                using (RegistryKey k = Registry.CurrentUser.OpenSubKey(KeyPath))
                {
                    if (k == null) return;
                    Speed = Clamp(Read(k, "Speed", Speed), SpeedMin, SpeedMax);
                    Toasters = Clamp(Read(k, "Toasters", Toasters), 0, CountMax);
                    Toast = Clamp(Read(k, "Toast", Toast), 0, CountMax);
                }
            }
            catch (Exception) { }
        }

        public static void Save()
        {
            using (RegistryKey k = Registry.CurrentUser.CreateSubKey(KeyPath))
            {
                k.SetValue("Speed", Speed, RegistryValueKind.DWord);
                k.SetValue("Toasters", Toasters, RegistryValueKind.DWord);
                k.SetValue("Toast", Toast, RegistryValueKind.DWord);
            }
        }
    }

    // One piece of artwork plus copies of it pre-scaled to the sizes actually drawn.
    class Sprite
    {
        public Bitmap Source;
        public float Ax, Ay;    // anchor: the same point on the body in every wingbeat frame
        readonly Dictionary<int, Bitmap> scaled = new Dictionary<int, Bitmap>();

        public Sprite(string resource, float ax, float ay)
        {
            using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream(resource))
            {
                if (s == null) throw new InvalidOperationException("Missing embedded sprite " + resource);
                using (Bitmap raw = new Bitmap(s))
                {
                    Source = new Bitmap(raw.Width, raw.Height, PixelFormat.Format32bppPArgb);
                    using (Graphics g = Graphics.FromImage(Source))
                        g.DrawImage(raw, new Rectangle(0, 0, raw.Width, raw.Height));
                }
            }
            Ax = ax; Ay = ay;
        }

        public Bitmap Get(float scale)
        {
            int key = (int)Math.Round(scale * 1000);
            Bitmap b;
            if (scaled.TryGetValue(key, out b)) return b;
            int w = Math.Max(1, (int)Math.Ceiling(Source.Width * scale));
            int h = Math.Max(1, (int)Math.Ceiling(Source.Height * scale));
            b = new Bitmap(w, h, PixelFormat.Format32bppPArgb);
            using (Graphics g = Graphics.FromImage(b))
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.CompositingMode = CompositingMode.SourceCopy;
                using (ImageAttributes ia = new ImageAttributes())
                {
                    ia.SetWrapMode(WrapMode.TileFlipXY);    // no dark fringe at the edges
                    g.DrawImage(Source, new Rectangle(0, 0, w, h), 0, 0, Source.Width, Source.Height, GraphicsUnit.Pixel, ia);
                }
            }
            scaled[key] = b;
            return b;
        }
    }

    static class Art
    {
        public const float SrcW = 2310f, SrcH = 1728f;   // frame the on-screen proportions are based on
        public const float FlapScale = 0.77f;            // brings the wingbeat frames to the toast's scale
        public static Sprite[] Flap, Toast;

        public static void Load()
        {
            if (Flap != null) return;
            Flap = new Sprite[]
            {
                new Sprite("flap_01.png", 163, 398), new Sprite("flap_02.png", 239, 345),
                new Sprite("flap_03.png", 319, 231), new Sprite("flap_04.png", 307, 190),
                new Sprite("flap_05.png", 280, 191), new Sprite("flap_06.png", 289, 191),
                new Sprite("flap_07.png", 262, 313), new Sprite("flap_08.png", 185, 380),
            };
            Toast = new Sprite[]
            {
                new Sprite("toast_1268_16.png", 118.8f, 89.1f), new Sprite("toast_1698_217.png", 119.8f, 89.2f),
                new Sprite("toast_781_453.png", 120.6f, 90.4f), new Sprite("toast_1958_510.png", 119.1f, 90.4f),
                new Sprite("toast_1428_1354.png", 119.5f, 90.3f),
            };
        }
    }

    class Flyer
    {
        public bool IsToaster;
        public float X, Y, Z, Speed, Phase, Period, Wobble;
        public bool Placed;
        public Sprite Slice;
    }

    // Everything in the air on one monitor (or in one window).
    class Flock
    {
        // Flight direction on screen (y down): the way the toasters face in the artwork.
        const float DirX = -0.94f, DirY = 0.34f;
        static readonly float[] Sizes = { 0.85f, 0.97f, 1.1f };
        static readonly Random Rnd = new Random();

        readonly List<Flyer> flyers = new List<Flyer>();
        readonly int w, h;
        readonly float s;
        float clock;

        static float R() { return (float)Rnd.NextDouble(); }

        public Flock(int width, int height)
        {
            w = Math.Max(1, width); h = Math.Max(1, height);
            s = Math.Max(w / Art.SrcW, h / Art.SrcH);
            for (int i = 0; i < Settings.Toasters; i++) flyers.Add(Make(true));
            for (int i = 0; i < Settings.Toast; i++) flyers.Add(Make(false));
            flyers.Sort(delegate(Flyer a, Flyer b) { return a.Z.CompareTo(b.Z); });
            foreach (Flyer f in flyers) Place(f, true);
        }

        Flyer Make(bool toaster)
        {
            Flyer f = new Flyer();
            f.IsToaster = toaster;
            f.Z = Sizes[Rnd.Next(Sizes.Length)];
            f.Speed = (95 + R() * 50) * f.Z;
            f.Phase = R();
            f.Period = 0.6f + R() * 0.2f;
            f.Wobble = R() * 6.283f;
            if (!toaster) f.Slice = Art.Toast[Rnd.Next(Art.Toast.Length)];
            return f;
        }

        float Margin(Flyer f) { return 330 * s * f.Z; }

        bool TooClose(Flyer f)
        {
            foreach (Flyer o in flyers)
            {
                if (o == f || !o.Placed) continue;
                float dx = o.X - f.X, dy = o.Y - f.Y;
                if (dx * dx + dy * dy < 300 * s * 300 * s) return true;
            }
            return false;
        }

        void Place(Flyer f, bool anywhere)
        {
            float m = Margin(f);
            for (int tries = 0; tries < 25; tries++)
            {
                if (anywhere)
                {
                    f.X = R() * (w + 2 * m) - m;
                    f.Y = R() * (h + 2 * m) - m;
                }
                else
                {
                    float wTop = w * Math.Abs(DirY), wRight = h * Math.Abs(DirX);
                    if (R() * (wTop + wRight) < wTop) { f.X = R() * w + m; f.Y = -m; }
                    else { f.X = w + m; f.Y = R() * h - m; }
                }
                if (!TooClose(f)) break;
            }
            f.Placed = true;
        }

        public void Update(float dt)
        {
            clock += dt;
            float speed = Settings.Speed / 100f;
            foreach (Flyer f in flyers)
            {
                float v = f.Speed * s * speed;
                f.X += DirX * v * dt;
                f.Y += DirY * v * dt;
                f.Phase = (f.Phase + dt / f.Period) % 1f;
                float m = Margin(f);
                if (f.X < -m || f.Y > h + m) Place(f, false);
            }
        }

        static readonly ColorMatrix Fade = new ColorMatrix();
        static readonly ImageAttributes FadeAttr = new ImageAttributes();

        static void DrawSprite(Graphics g, Sprite sp, float x, float y, float scale, float alpha)
        {
            if (alpha <= 0.004f) return;
            Bitmap b = sp.Get(scale);
            Rectangle dest = new Rectangle((int)Math.Round(x - sp.Ax * scale), (int)Math.Round(y - sp.Ay * scale), b.Width, b.Height);
            if (alpha >= 0.996f) { g.DrawImage(b, dest); return; }
            Fade.Matrix33 = alpha;
            FadeAttr.SetColorMatrix(Fade);
            g.DrawImage(b, dest, 0, 0, b.Width, b.Height, GraphicsUnit.Pixel, FadeAttr);
        }

        public void Draw(Graphics g)
        {
            g.CompositingMode = CompositingMode.SourceOver;
            g.CompositingQuality = CompositingQuality.HighSpeed;
            g.InterpolationMode = InterpolationMode.NearestNeighbor;
            g.PixelOffsetMode = PixelOffsetMode.Half;
            g.SmoothingMode = SmoothingMode.None;
            g.Clear(Color.Black);

            foreach (Flyer f in flyers)
            {
                float scale = s * f.Z;
                if (f.IsToaster)
                {
                    // Step through the eight frames. Each is held, then blended briefly into the next.
                    float pos = f.Phase * Art.Flap.Length;
                    int i = (int)pos % Art.Flap.Length, j = (i + 1) % Art.Flap.Length;
                    float t = Math.Max(0f, (pos - (float)Math.Floor(pos) - 0.55f) / 0.45f);
                    float fs = scale * Art.FlapScale;
                    // The body lifts as the wings come down and sinks as they rise.
                    float y = f.Y + (float)Math.Cos(f.Phase * Math.PI * 2) * 7 * scale;
                    if (t < 0.5f)
                    {
                        DrawSprite(g, Art.Flap[i], f.X, y, fs, 1f);
                        DrawSprite(g, Art.Flap[j], f.X, y, fs, t * 2);
                    }
                    else
                    {
                        DrawSprite(g, Art.Flap[i], f.X, y, fs, (1 - t) * 2);
                        DrawSprite(g, Art.Flap[j], f.X, y, fs, 1f);
                    }
                }
                else
                {
                    float bob = (float)Math.Sin(clock * 1.3 + f.Wobble) * 5 * scale;
                    DrawSprite(g, f.Slice, f.X, f.Y + bob, scale, 1f);
                }
            }
        }
    }

    enum Mode { FullScreen, Preview, Windowed }

    class SaverForm : Form
    {
        [DllImport("user32.dll")] static extern IntPtr SetParent(IntPtr child, IntPtr parent);
        [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr hWnd, int index);
        [DllImport("user32.dll")] static extern int SetWindowLong(IntPtr hWnd, int index, int value);
        [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr hWnd, out RECT rect);
        [StructLayout(LayoutKind.Sequential)] struct RECT { public int Left, Top, Right, Bottom; }

        readonly Mode mode;
        readonly Timer timer = new Timer();
        readonly Stopwatch watch = Stopwatch.StartNew();
        BufferedGraphics buffer;
        Graphics target;     // the window surface the buffer renders to; must outlive the buffer
        Flock flock;
        long lastTicks;
        Point mouseStart;
        bool mouseSeen;

        public SaverForm(Mode mode, Rectangle bounds, IntPtr previewParent)
        {
            this.mode = mode;
            Text = "Winged Breakfast";
            BackColor = Color.Black;
            StartPosition = FormStartPosition.Manual;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.Opaque, true);

            if (mode == Mode.Windowed)
            {
                ClientSize = new Size(1280, 720);
                StartPosition = FormStartPosition.CenterScreen;
            }
            else
            {
                FormBorderStyle = FormBorderStyle.None;
                ShowInTaskbar = false;
                if (mode == Mode.FullScreen)
                {
                    Bounds = bounds;
                    TopMost = true;
                }
                else
                {
                    SetParent(Handle, previewParent);
                    SetWindowLong(Handle, -16, GetWindowLong(Handle, -16) | 0x40000000);   // WS_CHILD
                    RECT r;
                    GetClientRect(previewParent, out r);
                    Location = new Point(0, 0);
                    Size = new Size(r.Right - r.Left, r.Bottom - r.Top);
                }
            }

            timer.Interval = 1;
            timer.Tick += delegate { Step(); };
        }

        protected override void OnShown(EventArgs e)
        {
            base.OnShown(e);
            if (mode == Mode.FullScreen) Cursor.Hide();
            Rebuild();
            timer.Start();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            if (flock != null) Rebuild();
        }

        void Rebuild()
        {
            int w = Math.Max(1, ClientSize.Width), h = Math.Max(1, ClientSize.Height);
            if (buffer != null) buffer.Dispose();
            if (target != null) target.Dispose();
            BufferedGraphicsContext ctx = BufferedGraphicsManager.Current;
            ctx.MaximumBuffer = new Size(w + 1, h + 1);
            target = CreateGraphics();
            buffer = ctx.Allocate(target, new Rectangle(0, 0, w, h));
            flock = new Flock(w, h);
            lastTicks = watch.ElapsedTicks;
        }

        void Step()
        {
            if (flock == null || buffer == null) return;
            long now = watch.ElapsedTicks;
            float dt = Math.Min(0.05f, (now - lastTicks) / (float)Stopwatch.Frequency);
            lastTicks = now;
            flock.Update(dt);
            flock.Draw(buffer.Graphics);
            buffer.Render();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            if (buffer != null) buffer.Render(e.Graphics);
        }

        void Quit()
        {
            if (mode == Mode.FullScreen) Application.Exit();
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            if (!mouseSeen) { mouseSeen = true; mouseStart = e.Location; return; }
            if (Math.Abs(e.X - mouseStart.X) > 8 || Math.Abs(e.Y - mouseStart.Y) > 8) Quit();
        }

        protected override void OnMouseDown(MouseEventArgs e) { base.OnMouseDown(e); Quit(); }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            base.OnKeyDown(e);
            if (mode == Mode.Windowed) { if (e.KeyCode == Keys.Escape) Close(); }
            else Quit();
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            timer.Stop();
            if (mode == Mode.FullScreen) Cursor.Show();
            base.OnFormClosed(e);
            if (mode != Mode.FullScreen) Application.Exit();
        }
    }

    class SettingsForm : Form
    {
        readonly TrackBar speed, toasters, toast;

        TrackBar AddRow(string title, int row, int min, int max, int tick, int value, string suffix)
        {
            int top = 16 + row * 64;
            Label name = new Label();
            name.Text = title; name.AutoSize = true; name.Location = new Point(16, top);
            Label shown = new Label();
            shown.AutoSize = false; shown.TextAlign = ContentAlignment.TopRight;
            shown.Location = new Point(300, top); shown.Size = new Size(84, 18);
            TrackBar bar = new TrackBar();
            bar.Minimum = min; bar.Maximum = max; bar.TickFrequency = tick;
            bar.SmallChange = 1; bar.LargeChange = tick;
            bar.Value = Math.Max(min, Math.Min(max, value));
            bar.Location = new Point(10, top + 18); bar.Size = new Size(380, 40);
            EventHandler update = delegate { shown.Text = bar.Value + suffix; };
            bar.ValueChanged += update;
            update(null, EventArgs.Empty);
            Controls.Add(name); Controls.Add(shown); Controls.Add(bar);
            return bar;
        }

        public SettingsForm()
        {
            Text = "Winged Breakfast Settings";
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false; MinimizeBox = false; ShowInTaskbar = true;
            StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(400, 262);
            Font = SystemFonts.MessageBoxFont;

            speed = AddRow("Speed", 0, Settings.SpeedMin, Settings.SpeedMax, 25, Settings.Speed, "%");
            toasters = AddRow("Toasters (per monitor)", 1, 0, Settings.CountMax, 5, Settings.Toasters, "");
            toast = AddRow("Slices of toast (per monitor)", 2, 0, Settings.CountMax, 5, Settings.Toast, "");

            Button ok = new Button();
            ok.Text = "OK"; ok.Size = new Size(84, 28); ok.Location = new Point(210, 220);
            ok.Click += delegate
            {
                Settings.Speed = speed.Value; Settings.Toasters = toasters.Value; Settings.Toast = toast.Value;
                Settings.Save();
                Close();
            };
            Button cancel = new Button();
            cancel.Text = "Cancel"; cancel.Size = new Size(84, 28); cancel.Location = new Point(302, 220);
            cancel.Click += delegate { Close(); };
            Controls.Add(ok); Controls.Add(cancel);
            AcceptButton = ok; CancelButton = cancel;
        }
    }

    static class Program
    {
        [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint ms);
        [DllImport("winmm.dll")] static extern uint timeEndPeriod(uint ms);
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        static void Bench(int w, int h, string outPath)
        {
            Art.Load();
            Flock flock = new Flock(w, h);
            using (Bitmap bmp = new Bitmap(w, h, PixelFormat.Format32bppPArgb))
            using (Graphics g = Graphics.FromImage(bmp))
            {
                for (int i = 0; i < 40; i++) { flock.Update(1 / 60f); flock.Draw(g); }   // warm the sprite cache
                Stopwatch sw = Stopwatch.StartNew();
                const int frames = 120;
                for (int i = 0; i < frames; i++) { flock.Update(1 / 60f); flock.Draw(g); }
                double ms = sw.Elapsed.TotalMilliseconds / frames;
                bmp.Save(outPath, ImageFormat.Png);
                File.WriteAllText(outPath + ".txt", string.Format("{0}x{1}: {2:0.00} ms per frame, {3} toasters, {4} toast", w, h, ms, Settings.Toasters, Settings.Toast));
            }
        }

        [STAThread]
        static void Main(string[] args)
        {
            try { SetProcessDPIAware(); } catch (Exception) { }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.ThreadException += delegate(object sender, System.Threading.ThreadExceptionEventArgs e)
            {
                try { File.WriteAllText(Path.Combine(Path.GetTempPath(), "WingedBreakfast-error.txt"), e.Exception.ToString()); } catch (Exception) { }
                Application.Exit();
            };
            Settings.Load();

            string a = args.Length > 0 ? args[0].ToLowerInvariant().Trim() : "/c";
            string rest = null;
            int colon = a.IndexOf(':');
            if (colon > 0) { rest = a.Substring(colon + 1); a = a.Substring(0, colon); }
            a = a.Replace('-', '/');

            if (a == "/bench" && args.Length >= 4)
            {
                try { Bench(int.Parse(args[1]), int.Parse(args[2]), args[3]); }
                catch (Exception ex) { File.WriteAllText(args[3] + ".txt", "FAILED: " + ex); }
                return;
            }
            if (a == "/c")
            {
                Application.Run(new SettingsForm());
                return;
            }

            Art.Load();
            timeBeginPeriod(1);
            try
            {
                if (a == "/p")
                {
                    string h = rest != null ? rest : (args.Length > 1 ? args[1] : null);
                    long handle;
                    if (h == null || !long.TryParse(h, out handle)) return;
                    Application.Run(new SaverForm(Mode.Preview, Rectangle.Empty, new IntPtr(handle)));
                }
                else if (a == "/w")
                {
                    Application.Run(new SaverForm(Mode.Windowed, Rectangle.Empty, IntPtr.Zero));
                }
                else if (a == "/s")
                {
                    foreach (Screen sc in Screen.AllScreens)
                        new SaverForm(Mode.FullScreen, sc.Bounds, IntPtr.Zero).Show();
                    Application.Run();
                }
                else
                {
                    Application.Run(new SettingsForm());
                }
            }
            finally { timeEndPeriod(1); }
        }
    }
}
