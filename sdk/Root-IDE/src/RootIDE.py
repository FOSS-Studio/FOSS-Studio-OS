#!/usr/bin/env python3
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
import subprocess, os, re, threading, time, shutil, json

# ══════════════════════════════════════════════════════════
#  CORES
# ══════════════════════════════════════════════════════════
DARK = {
    "bg":"#1e1e1e","bg2":"#252526","bg3":"#2d2d30","bg4":"#3e3e42",
    "fg":"#d4d4d4","fg2":"#858585","accent":"#007acc","accent2":"#0062a3",
    "green":"#4ec9b0","yellow":"#dcdcaa","red":"#f44747","orange":"#ce9178",
    "purple":"#c586c0","comment":"#6a9955","string":"#ce9178",
    "keyword":"#569cd6","type":"#4ec9b0","number":"#b5cea8",
    "border":"#3e3e42","selbg":"#094771","cursor":"#aeafad",
    "tab_active":"#1e1e1e","tab_inactive":"#2d2d30",
}
LIGHT = {
    "bg":"#ffffff","bg2":"#f3f3f3","bg3":"#ececec","bg4":"#d4d4d4",
    "fg":"#333333","fg2":"#717171","accent":"#007acc","accent2":"#005a9e",
    "green":"#007700","yellow":"#795e26","red":"#cd3131","orange":"#a31515",
    "purple":"#af00db","comment":"#008000","string":"#a31515",
    "keyword":"#0000ff","type":"#267f99","number":"#098658",
    "border":"#d4d4d4","selbg":"#add6ff","cursor":"#333333",
    "tab_active":"#ffffff","tab_inactive":"#ececec",
}
SDK_TOOLS = os.path.expanduser("~/os/sdk/tools")
SESSION_FILE = os.path.expanduser("~/.rootide_session.json")


# ══════════════════════════════════════════════════════════
#  DIALOG: NOVO APP
# ══════════════════════════════════════════════════════════
class NewAppDialog(tk.Toplevel):
    def __init__(self, parent):
        super().__init__(parent.root)
        self.parent = parent
        self.result = None
        c = parent.c
        self.title("Novo App")
        self.geometry("420x480")
        self.minsize(380, 420)
        self.configure(bg="#16161e")
        self.grab_set()
        self.transient(parent.root)
        self.resizable(True, True)

        # liquid glass — barra inferior
        btn_bar = tk.Frame(self, bg="#1c1c28", pady=10,
                           highlightbackground="#2e2e4a", highlightthickness=1)
        btn_bar.pack(side=tk.BOTTOM, fill=tk.X)
        tk.Button(btn_bar, text="Cancelar", bg="#252535", fg="#8888aa",
                 font=("Segoe UI",10), relief=tk.FLAT, padx=16, pady=6,
                 activebackground="#2e2e42", activeforeground="#aaaacc",
                 cursor="hand2", command=self.destroy).pack(side=tk.RIGHT, padx=(4,12))
        tk.Button(btn_bar, text="Criar", bg=c["accent"], fg="#fff",
                 activebackground=c["accent2"], activeforeground="#fff",
                 font=("Segoe UI",10,"bold"), relief=tk.FLAT, padx=16, pady=6,
                 cursor="hand2", command=self._create).pack(side=tk.RIGHT, padx=4)

        tk.Frame(self, bg="#2e2e4a", height=1).pack(side=tk.BOTTOM, fill=tk.X)

        canvas = tk.Canvas(self, bg="#16161e", highlightthickness=0)
        sb = tk.Scrollbar(self, orient="vertical", command=canvas.yview)
        canvas.configure(yscrollcommand=sb.set)
        sb.pack(side=tk.RIGHT, fill=tk.Y)
        canvas.pack(fill=tk.BOTH, expand=True)

        inner = tk.Frame(canvas, bg="#16161e")
        win_id = canvas.create_window(0, 0, anchor="nw", window=inner)

        def _resize(e):
            canvas.configure(scrollregion=canvas.bbox("all"))
            canvas.itemconfig(win_id, width=e.width)
        canvas.bind("<Configure>", _resize)

        # liquid glass — card interno
        frm = tk.Frame(inner, bg="#1c1c28",
                       highlightbackground="#2e2e4a", highlightthickness=1)
        frm.pack(fill=tk.X, padx=20, pady=16)

        def field(lbl, val="", hint=""):
            tk.Label(frm, text=lbl, bg="#1c1c28", fg="#7070a0",
                     font=("Segoe UI",9)).pack(anchor="w", pady=(10,2), padx=12)
            v = tk.StringVar(value=val)
            e = tk.Entry(frm, textvariable=v, bg="#22222e", fg="#c8c8e8",
                        font=("Consolas",11), insertbackground="#7070cc",
                        relief=tk.FLAT, highlightthickness=1,
                        highlightbackground="#2e2e4a", highlightcolor=c["accent"])
            e.pack(fill=tk.X, ipady=6, ipadx=8, padx=12)
            if hint:
                tk.Label(frm, text=hint, bg="#1c1c28", fg="#4a4a6a",
                         font=("Segoe UI",8)).pack(anchor="w", padx=12)
            return v

        self.v_name    = field("Nome do App", "MeuApp")
        self.v_pkg     = field("Package", "com.dev.meuapp", "ex: com.empresa.app")
        self.v_version = field("Versão", "1.0")
        self.v_api     = field("API Mínima", "1", "API 1 = versão base do OS")

        def upd(*_):
            n = self.v_name.get().lower().replace(" ","").replace("-","")
            self.v_pkg.set(f"com.dev.{n}")
        self.v_name.trace_add("write", upd)

    def _create(self):
        name = self.v_name.get().strip()
        if not name:
            messagebox.showerror("Erro", "Nome obrigatório!", parent=self)
            return
        self.result = {
            "name": name,
            "package": self.v_pkg.get().strip(),
            "version": self.v_version.get().strip() or "1.0",
            "api": self.v_api.get().strip() or "1",
            "perms": ["DISPLAY"],
        }
        self.destroy()


# ══════════════════════════════════════════════════════════
#  DIALOG: BUSCAR E SUBSTITUIR
# ══════════════════════════════════════════════════════════
class FindDialog(tk.Toplevel):
    def __init__(self, parent):
        super().__init__(parent.root)
        self.parent = parent
        c = parent.c
        self.title("Buscar / Substituir")
        self.geometry("460x160")
        self.resizable(False, False)
        self.configure(bg=c["bg"])
        self.transient(parent.root)

        g = tk.Frame(self, bg=c["bg"])
        g.pack(fill=tk.BOTH, padx=16, pady=14)
        g.columnconfigure(1, weight=1)

        self.v_find = tk.StringVar()
        self.v_repl = tk.StringVar()

        for i,(lbl,v) in enumerate([("Buscar:",self.v_find),("Substituir:",self.v_repl)]):
            tk.Label(g, text=lbl, bg=c["bg"], fg=c["fg2"],
                     font=("Segoe UI",10), width=10, anchor="e").grid(row=i,column=0,padx=(0,8),pady=5)
            tk.Entry(g, textvariable=v, bg=c["bg3"], fg=c["fg"],
                    font=("Consolas",11), insertbackground=c["cursor"],
                    relief=tk.FLAT, highlightthickness=1,
                    highlightbackground=c["border"], highlightcolor=c["accent"]
                    ).grid(row=i,column=1,sticky="ew",ipady=5)

        br = tk.Frame(g, bg=c["bg"])
        br.grid(row=2, column=0, columnspan=2, pady=(10,0), sticky="e")
        for txt,fn in [("Buscar",self._find),("Substituir",self._repl_one),("Subs. Tudo",self._repl_all)]:
            tk.Button(br, text=txt, bg=c["bg3"], fg=c["fg"],
                     activebackground=c["bg4"], font=("Segoe UI",10),
                     relief=tk.FLAT, padx=12, pady=5, cursor="hand2",
                     command=fn).pack(side=tk.LEFT, padx=3)

        self.v_find.trace_add("write", lambda *_: self._find())

    def _ed(self):
        tab = self.parent.notebook.select()
        for p,(f,e,_) in self.parent.tabs.items():
            if str(f)==str(tab): return e
        return None

    def _find(self):
        ed = self._ed()
        if not ed: return
        q = self.v_find.get()
        ed.tag_remove("found","1.0",tk.END)
        if not q: return
        ed.tag_config("found", background="#613214", foreground="#d4d4d4")
        s, n, first = "1.0", 0, None
        while True:
            pos = ed.search(q, s, tk.END)
            if not pos: break
            end = f"{pos}+{len(q)}c"
            ed.tag_add("found", pos, end)
            if not first: first = pos
            s = end; n += 1
        self.parent.log(f"'{q}': {n} resultado(s)")
        if first: ed.see(first)

    def _repl_one(self):
        ed = self._ed()
        if not ed: return
        q,r = self.v_find.get(), self.v_repl.get()
        pos = ed.search(q,"insert",tk.END)
        if pos:
            ed.delete(pos,f"{pos}+{len(q)}c")
            ed.insert(pos,r)

    def _repl_all(self):
        ed = self._ed()
        if not ed: return
        q,r = self.v_find.get(), self.v_repl.get()
        content = ed.get("1.0",tk.END)
        n = content.count(q)
        ed.delete("1.0",tk.END)
        ed.insert("1.0",content.replace(q,r))
        self.parent.log(f"Substituídas {n} ocorrência(s)")


# ══════════════════════════════════════════════════════════
#  DIALOG: HISTÓRICO
# ══════════════════════════════════════════════════════════
class HistoryDialog(tk.Toplevel):
    def __init__(self, parent):
        super().__init__(parent.root)
        self.title("Histórico de Builds")
        self.geometry("500x360")
        c = parent.c
        self.configure(bg=c["bg"])
        self.transient(parent.root)

        tk.Label(self, text="Histórico de Builds", bg=c["bg"], fg=c["fg"],
                 font=("Segoe UI",12,"bold")).pack(pady=(14,8), padx=16, anchor="w")
        tk.Frame(self, bg=c["border"], height=1).pack(fill=tk.X, padx=16)

        frm = tk.Frame(self, bg=c["bg"])
        frm.pack(fill=tk.BOTH, expand=True, padx=16, pady=8)

        ys = tk.Scrollbar(frm)
        ys.pack(side=tk.RIGHT, fill=tk.Y)
        lb = tk.Listbox(frm, bg=c["bg2"], fg=c["fg"], font=("Consolas",10),
                        yscrollcommand=ys.set, borderwidth=0,
                        selectbackground=c["selbg"], highlightthickness=0,
                        activestyle="none")
        lb.pack(fill=tk.BOTH, expand=True)
        ys.config(command=lb.yview)

        if not parent.build_history:
            lb.insert(tk.END, "  Nenhum build ainda.")
        for b in reversed(parent.build_history[-60:]):
            s = "✓" if b["ok"] else "✗"
            lb.insert(tk.END, f"  {s}  {b['ts']}   {b['project']}   {b['elapsed']}s")
            lb.itemconfig(tk.END, fg=(parent.c["green"] if b["ok"] else parent.c["red"]))


# ══════════════════════════════════════════════════════════
#  MAIN
# ══════════════════════════════════════════════════════════
class RootIDE:
    def __init__(self):
        self.root = tk.Tk()
        self.root.title("Root-IDE")
        self.root.minsize(900, 600)
        self.c = dict(DARK)
        self.tabs = {}
        self.build_history = []
        self.project_path = None
        self._term_hist = []
        self._term_idx = 0
        self._emulator_proc = None
        self._minimap_visible = True
        self._minimap_map = {}   # path -> minimap canvas
        self._errors_visible = True
        self._errors = []          # lista de (file, line, msg)
        self._autocomplete_win = None
        self._autocomplete_ed_bind = None
        self._autocomplete_funcid = None

        self._apply_style()
        self._build_menubar()
        self._build_ui()
        self._bindings()

        self.root.after(100, self._restore_session)
        self.root.after(300, self._fix_sash)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

        self.log("Root-IDE pronto", "green")
        self.root.mainloop()

    def _save_session(self):
        open_files = []
        active_tab = self.notebook.select()
        active_path = None
        for path, (frame, ed, _) in self.tabs.items():
            if str(frame) == str(active_tab):
                active_path = path
            try:
                cursor_pos = ed.index(tk.INSERT) if ed else "1.0"
            except:
                cursor_pos = "1.0"
            open_files.append({"path": path, "cursor": cursor_pos})

        session = {
            "project_path": self.project_path,
            "open_files": open_files,
            "active_file": active_path,
            "geometry":  self.root.geometry(),
            "maximized": (self.root.state() in ("zoomed","iconic") or
                          self.root.attributes("-zoomed") if hasattr(self.root,"attributes") else False),
            "theme": "dark" if self.c["bg"] == DARK["bg"] else "light",
        }
        try:
            with open(SESSION_FILE, "w") as f:
                json.dump(session, f, indent=2)
        except:
            pass

    def _fix_sash(self):
        """Posiciona o sash do vpane: console ocupa ~22% da altura."""
        try:
            h = self.root.winfo_height()
            if h < 100:
                h = self.root.winfo_screenheight()
            self._vpane.sash_place(0, 0, int(h * 0.78))
        except:
            pass

    def _maximize_window(self):
        """Maximiza a janela principal — funciona em Linux, Windows e macOS."""
        try:
            self.root.state("zoomed")
        except:
            try:
                self.root.attributes("-zoomed", True)
            except:
                w = self.root.winfo_screenwidth()
                h = self.root.winfo_screenheight()
                self.root.geometry(f"{w}x{h}+0+0")

    def _restore_session(self):
        if not os.path.isfile(SESSION_FILE):
            self.log("Nenhuma sessão anterior encontrada.", "comment")
            self._maximize_window()
            return
        try:
            with open(SESSION_FILE) as f:
                session = json.load(f)
        except:
            return

        geo      = session.get("geometry", "")
        maximized = session.get("maximized", False)
        try:
            if geo:
                self.root.geometry(geo)
        except:
            pass
        if maximized:
            try:
                self.root.state("zoomed")       # Windows/macOS
            except:
                self.root.attributes("-zoomed", True)  # Linux

        if session.get("theme") == "light":
            self.c = dict(LIGHT)

        proj = session.get("project_path")
        if proj and os.path.isdir(proj):
            self.project_path = proj
            self.root.title(f"Root-IDE — {os.path.basename(proj)}")
            self._load_tree()
            self.log(f"Sessão restaurada: {os.path.basename(proj)}", "accent")
            self._status(os.path.basename(proj))

        active_path = session.get("active_file")
        for entry in session.get("open_files", []):
            path = entry.get("path","")
            cursor = entry.get("cursor","1.0")
            if os.path.isfile(path):
                self.open_file(path)
                if path in self.tabs:
                    _, ed, _ = self.tabs[path]
                    try:
                        if ed:
                            ed.mark_set(tk.INSERT, cursor)
                            ed.see(cursor)
                    except:
                        pass

        if active_path and active_path in self.tabs:
            frame, _, _ = self.tabs[active_path]
            self.notebook.select(frame)

        # se sessão antiga não tinha maximized, maximiza mesmo assim
        import json as _json
        try:
            with open(SESSION_FILE) as _f:
                _s = _json.load(_f)
            if _s.get("maximized", True):
                self._maximize_window()
        except:
            self._maximize_window()

    def _on_close(self):
        self._save_session()
        self.root.destroy()

    def _apply_style(self):
        c = self.c
        bg = c["bg"]
        self.root.configure(bg=bg)
        s = ttk.Style()
        s.theme_use("clam")

        s.configure("Treeview",
                    background=c["bg2"], foreground=c["fg"],
                    fieldbackground=c["bg2"], borderwidth=0,
                    relief="flat", font=("Segoe UI",10), rowheight=22,
                    highlightthickness=0)
        s.configure("Treeview.Heading",
                    background=c["bg2"], foreground=c["fg2"],
                    borderwidth=0, relief="flat")
        s.map("Treeview",
              background=[("selected",c["selbg"])],
              foreground=[("selected","#ffffff")])
        s.layout("Treeview", [("Treeview.treearea", {"sticky": "nswe"})])

        s.configure("TNotebook",
                    background=c["bg2"], borderwidth=0,
                    tabmargins=0, relief="flat", highlightthickness=0)
        s.configure("TNotebook.Tab",
                    background=c["tab_inactive"], foreground=c["fg2"],
                    padding=[14,6], font=("Segoe UI",10),
                    borderwidth=0, relief="flat")
        s.map("TNotebook.Tab",
              background=[("selected",c["tab_active"]),
                          ("active",  c["bg3"])],
              foreground=[("selected",c["fg"]),
                          ("active",  c["fg"])])

        s.configure("TPanedwindow", background=c["bg"], borderwidth=0,
                    relief="flat", highlightthickness=0)
        s.configure("Sash", sashthickness=1,
                    background=c["border"], relief="flat", borderwidth=0)
        s.configure("TFrame", background=c["bg"], borderwidth=0,
                    relief="flat", highlightthickness=0)

        # remove todas as bordas globalmente
        self.root.option_add("*tearOff", False)
        self.root.option_add("*highlightThickness", 0)
        self.root.option_add("*highlightBackground", bg)
        self.root.option_add("*highlightColor", bg)
        self.root.option_add("*borderWidth", 0)
        self.root.option_add("*relief", "flat")
        self.root.option_add("*Notebook.borderWidth", 0)
        self.root.option_add("*Notebook.highlightThickness", 0)


    def _build_menubar(self):
        c = self.c
        mb = tk.Menu(self.root, bg=c["bg2"], fg=c["fg"],
                     activebackground=c["accent"], activeforeground="#fff",
                     borderwidth=0, relief=tk.FLAT)

        def add_menu(label, items):
            m = tk.Menu(mb, tearoff=0, bg=c["bg2"], fg=c["fg"],
                       activebackground=c["accent"], activeforeground="#fff",
                       borderwidth=1, relief=tk.FLAT,
                       font=("Segoe UI",10))
            for item in items:
                if item is None:
                    m.add_separator()
                else:
                    lbl, cmd = item[0], item[1]
                    acc = item[2] if len(item)>2 else ""
                    m.add_command(label=lbl, command=cmd, accelerator=acc)
            mb.add_cascade(label=label, menu=m)

        add_menu("Arquivo", [
            ("Abrir Projeto...",  self.open_project,   "Ctrl+O"),
            ("Novo App...",       self.new_app,         "Ctrl+N"),
            ("Templates...",      self.show_templates,  "Ctrl+T"),
            None,
            ("Salvar",            self.save_file,       "Ctrl+S"),
            ("Salvar Tudo",       self.save_all,        "Ctrl+Shift+S"),
            ("Fechar Aba",        self.close_tab,       "Ctrl+W"),
            None,
            ("Sair",              self.root.quit),
        ])
        add_menu("Editar", [
            ("Desfazer",              self._undo,         "Ctrl+Z"),
            ("Refazer",               self._redo,         "Ctrl+Y"),
            None,
            ("Buscar / Substituir",   self.find_replace,  "Ctrl+H"),
        ])
        add_menu("Build", [
            ("Build",               self.build,       "F5"),
            ("Build + Deploy...",   self.build_deploy,"F7"),
            None,
            ("▶ Rodar no Emulador", self.run_emulator,"F8"),
            ("■ Parar Emulador",    self.stop_emulator),
            None,
            ("Histórico de Builds", self.show_history),
        ])
        add_menu("View", [
            ("Tema Escuro",   self.dark_theme),
            ("Tema Claro",    self.light_theme),
            None,
            ("Minimap",       self.toggle_minimap),
            ("Painel Erros",  self.toggle_errors),
        ])
        add_menu("Projeto", [
            ("Permissões do App...", self.show_permissions),
            None,
            ("Editar app.xml",       self.open_app_xml),
        ])

        self.root.config(menu=mb)

    def _build_ui(self):
        c = self.c

        self.statusbar = tk.Label(self.root, text="  Pronto",
                                  bg=c["accent"], fg="#fff",
                                  font=("Segoe UI",9), anchor="w")
        self.statusbar.pack(side=tk.BOTTOM, fill=tk.X)

        pane = tk.PanedWindow(self.root, orient=tk.HORIZONTAL,
                              bg=c["bg2"], sashwidth=1, sashpad=0,
                              sashrelief=tk.FLAT, bd=0, showhandle=False)
        pane.pack(fill=tk.BOTH, expand=True)

        sb = tk.Frame(pane, bg=c["bg2"], width=220)
        sb.pack_propagate(False)
        self._build_sidebar(sb)
        pane.add(sb, minsize=140)

        center = tk.Frame(pane, bg=c["bg"])
        pane.add(center, minsize=600)
        self._build_center(center)

    def _build_sidebar(self, parent):
        c = self.c

        hdr = tk.Frame(parent, bg=c["bg2"])
        hdr.pack(fill=tk.X)
        tk.Label(hdr, text="EXPLORER", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",9,"bold")).pack(side=tk.LEFT, padx=12, pady=7)
        tk.Button(hdr, text="↺", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",11), relief=tk.FLAT, cursor="hand2",
                 bd=0, command=self._load_tree).pack(side=tk.RIGHT, padx=6)

        tk.Frame(parent, bg=c["border"], height=1).pack(fill=tk.X)

        frm = tk.Frame(parent, bg=c["bg2"])
        frm.pack(fill=tk.BOTH, expand=True)

        ys = tk.Scrollbar(frm, bg=c["bg3"], troughcolor=c["bg2"],
                          width=8, relief=tk.FLAT, bd=0, highlightthickness=0)
        ys.pack(side=tk.RIGHT, fill=tk.Y)
        self.tree = ttk.Treeview(frm, show="tree", selectmode="browse",
                                  yscrollcommand=ys.set)
        self.tree.pack(fill=tk.BOTH, expand=True)

        ys.config(command=self.tree.yview)
        self._add_scroll(self.tree)
        self.tree.bind("<Double-1>", self._tree_open)
        self.tree.bind("<Button-3>", self._tree_ctx)

    def _build_center(self, parent):
        c = self.c

        vpane = tk.PanedWindow(parent, orient=tk.VERTICAL,
                               bg=c["bg"], sashwidth=1, sashpad=0,
                               sashrelief=tk.FLAT, bd=0, showhandle=False)
        vpane.pack(fill=tk.BOTH, expand=True)

        nb_frame = tk.Frame(vpane, bg=c["bg"], highlightthickness=0, bd=0)
        self.notebook = ttk.Notebook(nb_frame)
        self.notebook.pack(fill=tk.BOTH, expand=True)
        self.notebook.bind("<Button-2>", self._tab_mid_close)

        def _nb_scroll(event):
            tabs = self.notebook.tabs()
            if not tabs: return
            cur = self.notebook.index("current") if self.notebook.select() else 0
            if event.num == 4 or event.delta > 0:
                self.notebook.select(max(0, cur - 1))
            elif event.num == 5 or event.delta < 0:
                self.notebook.select(min(len(tabs)-1, cur + 1))
        self.notebook.bind("<MouseWheel>", _nb_scroll)
        self.notebook.bind("<Button-4>",   _nb_scroll)
        self.notebook.bind("<Button-5>",   _nb_scroll)

        vpane.add(nb_frame, minsize=100)

        bot_frame = tk.Frame(vpane, bg=c["bg"], highlightthickness=0, bd=0)
        vpane.add(bot_frame, minsize=80)
        self._vpane = vpane  # guardar ref pra ajustar sash depois

        bot = tk.PanedWindow(bot_frame, orient=tk.HORIZONTAL,
                             bg=c["bg"], sashwidth=1, sashpad=0,
                             sashrelief=tk.FLAT, bd=0, showhandle=False)
        bot.pack(fill=tk.BOTH, expand=True)

        cf = tk.Frame(bot, bg=c["bg"])
        self._panel_header(cf, "CONSOLE", lambda: self._clear_console())
        cs = tk.Scrollbar(cf, bg=c["bg3"], troughcolor=c["bg"], width=8, relief=tk.FLAT)
        cs.pack(side=tk.RIGHT, fill=tk.Y)
        self.console = tk.Text(cf, bg=c["bg"], fg=c["fg"],
                               font=("Consolas",10), state=tk.DISABLED,
                               borderwidth=0, wrap=tk.WORD,
                               yscrollcommand=cs.set, padx=8, pady=4)
        self.console.pack(fill=tk.BOTH, expand=True)
        cs.config(command=self.console.yview)
        self._add_scroll(self.console)
        for tag,col in [("green",c["green"]),("red",c["red"]),("yellow",c["yellow"]),
                        ("comment",c["comment"]),("accent",c["accent"]),
                        ("orange",c["orange"]),("fg",c["fg"])]:
            self.console.tag_config(tag, foreground=col)
        bot.add(cf, minsize=150)

        tf = tk.Frame(bot, bg=c["bg"])
        self._panel_header(tf, "TERMINAL", lambda: self._clear_terminal())
        ts = tk.Scrollbar(tf, bg=c["bg3"], troughcolor=c["bg"], width=8, relief=tk.FLAT)
        ts.pack(side=tk.RIGHT, fill=tk.Y)
        self.terminal = tk.Text(tf, bg=c["bg"], fg=c["green"],
                                font=("Consolas",10), borderwidth=0,
                                insertbackground=c["cursor"],
                                yscrollcommand=ts.set, padx=8, pady=4)
        self.terminal.pack(fill=tk.BOTH, expand=True)
        ts.config(command=self.terminal.yview)
        self._add_scroll(self.terminal)
        self.terminal.insert(tk.END,"$ ")
        self.terminal.bind("<Return>", self._term_enter)
        self.terminal.bind("<Up>",     self._term_up)
        self.terminal.bind("<Down>",   self._term_down)
        bot.add(tf, minsize=150)

        # painel de erros (oculto por padrão até ter erros)
        ef = tk.Frame(bot, bg=c["bg"])
        self._panel_header(ef, "ERROS", lambda: self._clear_errors())
        err_scroll = tk.Scrollbar(ef, bg=c["bg3"], troughcolor=c["bg"],
                                  width=8, relief=tk.FLAT)
        err_scroll.pack(side=tk.RIGHT, fill=tk.Y)
        self.error_list = tk.Listbox(ef, bg=c["bg"], fg=c["red"],
                                     font=("Consolas",9), borderwidth=0,
                                     selectbackground=c["selbg"],
                                     highlightthickness=0, activestyle="none",
                                     yscrollcommand=err_scroll.set)
        self.error_list.pack(fill=tk.BOTH, expand=True)
        err_scroll.config(command=self.error_list.yview)
        self.error_list.bind("<Double-1>", self._error_jump)
        self._error_frame = ef

    def _panel_header(self, parent, title, clear_fn):
        c = self.c
        hdr = tk.Frame(parent, bg=c["bg2"])
        hdr.pack(fill=tk.X)
        tk.Label(hdr, text=title, bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8,"bold")).pack(side=tk.LEFT, padx=10, pady=4)
        tk.Button(hdr, text="Limpar", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8), relief=tk.FLAT, cursor="hand2",
                 bd=0, command=clear_fn).pack(side=tk.RIGHT, padx=8)
        tk.Frame(parent, bg=c["border"], height=1).pack(fill=tk.X)

    def _add_scroll(self, widget):
        def _scroll(event):
            if event.num == 4 or event.delta > 0:
                widget.yview_scroll(-1, "units")
            elif event.num == 5 or event.delta < 0:
                widget.yview_scroll(1, "units")
        widget.bind("<MouseWheel>", _scroll)
        widget.bind("<Button-4>", _scroll)
        widget.bind("<Button-5>", _scroll)
        widget.bind("<4>", _scroll)
        widget.bind("<5>", _scroll)

    def _bindings(self):
        r = self.root
        r.bind("<Control-s>", lambda e: self.save_file())
        r.bind("<Control-S>", lambda e: self.save_all())
        r.bind("<Control-o>", lambda e: self.open_project())
        r.bind("<Control-n>", lambda e: self.new_app())
        r.bind("<Control-w>", lambda e: self.close_tab())
        r.bind("<Control-h>", lambda e: self.find_replace())
        r.bind("<Control-z>", lambda e: self._undo())
        r.bind("<Control-y>", lambda e: self._redo())
        r.bind("<F5>",        lambda e: self.build())
        r.bind("<F7>",        lambda e: self.build_deploy())
        r.bind("<F8>",        lambda e: self.run_emulator())
        r.bind("<Control-space>", lambda e: self._trigger_autocomplete())
        r.bind("<Control-g>", lambda e: self._goto_line())
        r.bind("<Control-t>", lambda e: self.show_templates())
        r.bind("<Control-T>", lambda e: self.show_templates())
        r.bind("<Control-d>", self._on_ctrl_d)
        r.bind("<Control-D>", self._on_ctrl_d)

    def log(self, text, tag=None):
        def _do():
            self.console.config(state=tk.NORMAL)
            ts = time.strftime("%H:%M:%S")
            self.console.insert(tk.END, f"[{ts}] ", "comment")
            self.console.insert(tk.END, str(text).rstrip()+"\n", tag or "fg")
            self.console.see(tk.END)
            self.console.config(state=tk.DISABLED)
        self.root.after(0, _do)

    def _clear_console(self):
        self.console.config(state=tk.NORMAL)
        self.console.delete("1.0",tk.END)
        self.console.config(state=tk.DISABLED)

    def _status(self, text):
        self.root.after(0, lambda: self.statusbar.config(text=f"  {text}"))

    def open_project(self):
        path = filedialog.askdirectory(
            title="Selecionar Pasta do Projeto",
            mustexist=True,
            initialdir=os.path.expanduser("~")
        )
        if not path: return
        self.project_path = path
        self.root.title(f"Root-IDE — {os.path.basename(path)}")
        self._load_tree()
        self.log(f"Projeto: {path}", "accent")
        self._status(f"{os.path.basename(path)}")
        self._save_session()

    def _load_tree(self):
        if not self.project_path: return
        self.tree.delete(*self.tree.get_children())
        root_node = self.tree.insert("","end",
                                     text=f"  {os.path.basename(self.project_path)}",
                                     values=[self.project_path], open=True)
        self._fill_tree(root_node, self.project_path)

    def _fill_tree(self, parent, path):
        try:
            items = sorted(os.listdir(path),
                          key=lambda x:(not os.path.isdir(os.path.join(path,x)), x.lower()))
            for item in items:
                if item.startswith("."): continue
                full = os.path.join(path, item)
                if os.path.isdir(full):
                    node = self.tree.insert(parent,"end",
                                           text=f"  ▸ {item}", values=[full])
                    self._fill_tree(node, full)
                else:
                    self.tree.insert(parent,"end",
                                    text=f"      {item}", values=[full])
        except PermissionError:
            pass

    def _tree_open(self, event):
        item = self.tree.selection()
        if not item: return
        vals = self.tree.item(item[0])["values"]
        if not vals: return
        path = vals[0]
        if os.path.isfile(path): self.open_file(path)

    def _tree_ctx(self, event):
        item = self.tree.identify_row(event.y)
        if not item: return
        self.tree.selection_set(item)
        vals = self.tree.item(item)["values"]
        if not vals: return
        path = vals[0]
        c = self.c
        m = tk.Menu(self.root, tearoff=0, bg=c["bg2"], fg=c["fg"],
                   activebackground=c["accent"], activeforeground="#fff",
                   borderwidth=0, font=("Segoe UI",10))
        if os.path.isfile(path):
            m.add_command(label="Abrir", command=lambda: self.open_file(path))
            m.add_separator()
        m.add_command(label="Renomear",      command=lambda: self._rename(path))
        m.add_command(label="Novo Arquivo",  command=lambda: self._new_file(path))
        m.add_command(label="De Template...", command=self.show_templates)
        m.add_separator()
        m.add_command(label="Deletar", command=lambda: self._delete(path))
        m.tk_popup(event.x_root, event.y_root)

    def _simple_dialog(self, title, label, default, btn_text, callback):
        c = self.c
        dlg = tk.Toplevel(self.root)
        dlg.title(title)
        dlg.geometry("360x130")
        dlg.minsize(300,110)
        dlg.configure(bg=c["bg"])
        dlg.grab_set()
        dlg.transient(self.root)

        bf = tk.Frame(dlg, bg=c["bg3"], pady=8)
        bf.pack(side=tk.BOTTOM, fill=tk.X)
        tk.Button(bf, text="Cancelar", bg=c["bg4"], fg=c["fg"],
                 font=("Segoe UI",10), relief=tk.FLAT, padx=12, pady=5,
                 cursor="hand2", command=dlg.destroy).pack(side=tk.RIGHT, padx=(4,10))

        def do():
            val = v.get().strip()
            if val: callback(val)
            dlg.destroy()

        tk.Button(bf, text=btn_text, bg=c["accent"], fg="#fff",
                 font=("Segoe UI",10,"bold"), relief=tk.FLAT, padx=12, pady=5,
                 cursor="hand2", command=do).pack(side=tk.RIGHT, padx=4)

        tk.Frame(dlg, bg=c["border"], height=1).pack(side=tk.BOTTOM, fill=tk.X)

        frm = tk.Frame(dlg, bg=c["bg"])
        frm.pack(fill=tk.BOTH, expand=True, padx=16, pady=12)
        tk.Label(frm, text=label, bg=c["bg"], fg=c["fg2"],
                 font=("Segoe UI",10)).pack(anchor="w", pady=(0,4))
        v = tk.StringVar(value=default)
        e = tk.Entry(frm, textvariable=v, bg=c["bg3"], fg=c["fg"],
                    font=("Consolas",11), insertbackground=c["cursor"],
                    relief=tk.FLAT, highlightthickness=1,
                    highlightbackground=c["border"], highlightcolor=c["accent"])
        e.pack(fill=tk.X, ipady=5)
        e.select_range(0, tk.END)
        e.focus_set()
        e.bind("<Return>", lambda _: do())

    def _rename(self, path):
        def do(new_name):
            new_path = os.path.join(os.path.dirname(path), new_name)
            try:
                os.rename(path, new_path)
                if path in self.tabs:
                    self.tabs[new_path] = self.tabs.pop(path)
                self._load_tree()
                self.log(f"Renomeado → {new_name}", "green")
            except Exception as ex:
                messagebox.showerror("Erro", str(ex))
        self._simple_dialog("Renomear", "Novo nome:", os.path.basename(path), "Renomear", do)

    def _new_file(self, path):
        base = path if os.path.isdir(path) else os.path.dirname(path)
        def do(name):
            full = os.path.join(base, name)
            try:
                open(full,"w").close()
                self._load_tree()
                self.open_file(full)
                self.log(f"Criado: {name}", "green")
            except Exception as ex:
                messagebox.showerror("Erro", str(ex))
        self._simple_dialog("Novo Arquivo", "Nome do arquivo:", "NovoArquivo.java", "Criar", do)

    def _delete(self, path):
        n = os.path.basename(path)
        if not messagebox.askyesno("Deletar", f"Deletar '{n}'?", parent=self.root):
            return
        try:
            if os.path.isdir(path): shutil.rmtree(path)
            else: os.remove(path)
            if path in self.tabs:
                frame,_,_ = self.tabs.pop(path)
                self.notebook.forget(frame)
            self._load_tree()
            self.log(f"Deletado: {n}", "yellow")
        except Exception as ex:
            messagebox.showerror("Erro", str(ex))

    def open_file(self, path):
        if path in self.tabs:
            self.notebook.select(self.tabs[path][0])
            return
        c = self.c
        frame = tk.Frame(self.notebook, bg=c["bg"])

        wrap = tk.Frame(frame, bg=c["bg"], highlightthickness=0, bd=0)
        wrap.pack(fill=tk.BOTH, expand=True)

        ln = tk.Text(wrap, width=4, bg=c["bg2"], fg=c["comment"],
                    font=("Consolas",11), state=tk.DISABLED,
                    borderwidth=0, padx=6, pady=4, cursor="arrow",
                    takefocus=False)
        ln.pack(side=tk.LEFT, fill=tk.Y)

        tk.Frame(wrap, bg=c["border"], width=1).pack(side=tk.LEFT, fill=tk.Y)

        ed = tk.Text(wrap, bg=c["bg"], fg=c["fg"],
                    font=("Consolas",11), insertbackground=c["cursor"],
                    selectbackground=c["selbg"], selectforeground="#ffffff",
                    borderwidth=0, padx=10, pady=4, undo=True, wrap=tk.NONE)
        ed.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        vs = tk.Scrollbar(wrap, bg=c["bg3"], troughcolor=c["bg"],
                         width=8, relief=tk.FLAT)
        vs.pack(side=tk.RIGHT, fill=tk.Y)
        vs.config(command=lambda *a: (ed.yview(*a), ln.yview(*a)))
        ed.config(yscrollcommand=vs.set)

        # minimap
        mm = tk.Canvas(wrap, width=80, bg=c["bg2"], highlightthickness=0,
                       cursor="arrow")
        mm.pack(side=tk.RIGHT, fill=tk.Y)
        mm.bind("<ButtonRelease-1>", lambda e,ed=ed,mm=mm: self._minimap_click(e,ed,mm))

        hs = tk.Scrollbar(frame, orient=tk.HORIZONTAL,
                          bg=c["bg3"], troughcolor=c["bg"],
                          width=8, relief=tk.FLAT, command=ed.xview)
        hs.pack(side=tk.BOTTOM, fill=tk.X)
        ed.config(xscrollcommand=hs.set)

        try:
            with open(path,"r",encoding="utf-8",errors="replace") as f:
                ed.insert("1.0",f.read())
        except Exception as ex:
            ed.insert("1.0",f"Erro: {ex}")

        self._upd_ln(ed, ln)
        self._highlight(ed, path)
        ed.bind("<KeyRelease>", lambda e,ed=ed,ln=ln,path=path:
                (self._upd_ln(ed,ln), self._highlight(ed,path),
                 self._cur_status(ed), self._upd_minimap(ed),
                 self._check_autocomplete(e, ed)))
        ed.bind("<ButtonRelease>", lambda e,ed=ed: self._cur_status(ed))
        ed.bind("<Tab>", lambda e,ed=ed: self._ins_tab(ed))
        ed.bind("<Escape>", lambda e: self._hide_autocomplete())
        ed.bind("<Control-d>", self._on_ctrl_d)
        ed.bind("<Control-D>", self._on_ctrl_d)
        # navegação no autocomplete via teclado (popup é filho do editor)
        ed.bind("<Up>",    lambda e,ed=ed: self._ac_move(-1) or None if self._autocomplete_win else None)
        ed.bind("<Down>",  lambda e,ed=ed: self._ac_move(1)  or None if self._autocomplete_win else None)
        ed.bind("<Return>",lambda e,ed=ed: self._ac_apply(ed) or "break" if self._autocomplete_win else None)
        ed.bind("<Control-Button-1>", lambda e,ed=ed,path=path: self._goto_definition(e,ed,path))
        self._add_scroll(ed)

        tab_lbl = os.path.basename(path)

        if path.endswith(".java"):
            design_bar = tk.Frame(frame, bg=c["bg2"], pady=2)
            design_bar.pack(fill=tk.X, before=wrap)
            tk.Button(design_bar, text="✦ Design",
                     bg=c["bg3"], fg=c["accent"],
                     font=("Segoe UI",8,"bold"), relief=tk.FLAT,
                     padx=10, pady=3, cursor="hand2",
                     command=lambda p=path: self.open_design(p)
                     ).pack(side=tk.RIGHT, padx=6, pady=1)
            tk.Frame(design_bar, bg=c["border"], height=1).pack(side=tk.BOTTOM, fill=tk.X)

        self.notebook.add(frame, text=f"  {tab_lbl}  ")
        self.notebook.select(frame)
        self.tabs[path] = (frame, ed, ln)
        self._minimap_map[path] = mm
        self._status(os.path.basename(path))
        self.root.after(100, lambda: self._upd_minimap(ed))

    def _ins_tab(self, ed):
        ed.insert(tk.INSERT,"    ")
        return "break"

    def _upd_ln(self, ed, ln):
        ln.config(state=tk.NORMAL)
        ln.delete("1.0",tk.END)
        n = int(ed.index(tk.END).split(".")[0])
        ln.insert("1.0","\n".join(str(i) for i in range(1,n+1)))
        ln.config(state=tk.DISABLED)

    def _cur_status(self, ed):
        pos = ed.index(tk.INSERT)
        l,col = pos.split(".")
        self._status(f"Ln {l}, Col {int(col)+1}")

    def _highlight(self, ed, path=""):
        c = self.c
        ext = path.rsplit(".",1)[-1].lower() if "." in path else ""
        for t,col in [("kw",c["keyword"]),("tp",c["type"]),("st",c["string"]),
                      ("cm",c["comment"]),("nm",c["number"])]:
            ed.tag_config(t, foreground=col)
            ed.tag_remove(t,"1.0",tk.END)
        ed.tag_config("found", background="#613214", foreground="#d4d4d4")

        if ext=="java":
            for w in ["public","private","protected","class","interface","enum","void",
                      "int","long","float","double","boolean","char","byte","short",
                      "return","new","import","package","if","else","for","while","do",
                      "try","catch","finally","throw","throws","static","final","abstract",
                      "extends","implements","null","true","false","this","super",
                      "switch","case","break","continue"]:
                self._tag_word(ed,w,"kw")
            for w in ["String","Integer","Long","Double","Boolean","List","ArrayList",
                      "Map","HashMap","Canvas","Paint","Window","View","TextView",
                      "Button","DDSClient","Exception"]:
                self._tag_word(ed,w,"tp")
        elif ext=="xml":
            self._tag_rx(ed,r"</?[a-zA-Z][^>]*>","kw")
            self._tag_rx(ed,r'"[^"]*"',"st")
            self._tag_rx(ed,r"<!--.*?-->","cm")
        elif ext=="py":
            for w in ["def","class","import","from","return","if","elif","else","for",
                      "while","try","except","finally","with","as","pass","None","True",
                      "False","self","and","or","not","in","is","lambda"]:
                self._tag_word(ed,w,"kw")

        self._tag_rx(ed,r'"[^"\n]*"',"st")
        self._tag_rx(ed,r"'[^'\n]*'","st")
        self._tag_rx(ed,r"//.*$","cm")
        self._tag_rx(ed,r"#.*$","cm")
        self._tag_rx(ed,r"\b\d+\.?\d*\b","nm")

    def _tag_word(self, ed, word, tag):
        s = "1.0"
        pat = r"\b"+re.escape(word)+r"\b"
        while True:
            pos = ed.search(pat,s,tk.END,regexp=True)
            if not pos: break
            end = f"{pos}+{len(word)}c"
            ed.tag_add(tag,pos,end)
            s = end

    def _tag_rx(self, ed, pattern, tag):
        content = ed.get("1.0",tk.END)
        for m in re.finditer(pattern,content,re.MULTILINE):
            ed.tag_add(tag,f"1.0+{m.start()}c",f"1.0+{m.end()}c")

    def save_file(self):
        tab = self.notebook.select()
        if not tab: return
        for path,(frame,ed,_) in self.tabs.items():
            if str(frame)==str(tab):
                with open(path,"w",encoding="utf-8") as f:
                    f.write(ed.get("1.0",tk.END))
                self.log(f"Salvo: {os.path.basename(path)}", "green")
                return

    def save_all(self):
        for path,(_,ed,_) in self.tabs.items():
            try:
                if ed:
                    with open(path,"w",encoding="utf-8") as f:
                        f.write(ed.get("1.0",tk.END))
            except: pass
        self.log("Todos os arquivos salvos", "green")

    def close_tab(self):
        tab = self.notebook.select()
        if not tab: return
        for path,(frame,_,_) in list(self.tabs.items()):
            if str(frame)==str(tab):
                self.notebook.forget(frame)
                del self.tabs[path]
                return

    def _tab_mid_close(self, event):
        try:
            idx = self.notebook.index(f"@{event.x},{event.y}")
            self.notebook.forget(idx)
        except: pass

    def _undo(self):
        tab = self.notebook.select()
        for _,(f,ed,_) in self.tabs.items():
            if str(f)==str(tab):
                try: ed.edit_undo()
                except: pass

    def _redo(self):
        tab = self.notebook.select()
        for _,(f,ed,_) in self.tabs.items():
            if str(f)==str(tab):
                try: ed.edit_redo()
                except: pass

    def new_app(self):
        dlg = NewAppDialog(self)
        self.root.wait_window(dlg)
        if not dlg.result: return
        r = dlg.result
        base = self.project_path or os.path.expanduser("~")
        app_dir = os.path.join(base, r["name"])
        for d in ["src","assets","lib"]:
            os.makedirs(os.path.join(app_dir,d), exist_ok=True)
        perms = "\n".join(f'        <uses name="{p}"/>' for p in r["perms"])
        with open(os.path.join(app_dir,"app.xml"),"w") as f:
            f.write(f'''<?xml version="1.0" encoding="utf-8"?>
<app
    package="{r["package"]}"
    name="{r["name"]}"
    version="{r["version"]}"
    versionCode="1"
    minApi="{r["api"]}"
    entry="{r["name"]}">

    <permissions>
{perms}
    </permissions>

</app>
''')
        java_path = os.path.join(app_dir,"src",f"{r['name']}.java")
        with open(java_path,"w") as f:
            f.write(f'''import framework.*;

public class {r["name"]} {{
    public static void main(String[] args) throws Exception {{
        Canvas.loadFont("/system/fonts/DejaVuSans.ttf");

        Window win = new Window(100, 100, 400, 300);
        win.setBackgroundColor(Paint.rgb(30, 30, 30));

        TextView tv = new TextView(110, 130, 380, 50, "Hello from {r["name"]}!");
        tv.setTextColor(Paint.rgb(255, 255, 255));
        tv.setTextSize(24);

        win.add(tv);
        win.show();
    }}
}}
''')
        self.project_path = app_dir
        self.root.title(f"Root-IDE — {r['name']}")
        self._load_tree()
        self._status(r["name"])
        self.log(f"App '{r['name']}' criado em {app_dir}", "green")
        self.open_file(java_path)
        self._save_session()

    def _find_root(self):
        if not self.project_path: return None
        if os.path.isfile(os.path.join(self.project_path,"app.xml")):
            return self.project_path
        try:
            for item in os.listdir(self.project_path):
                sub = os.path.join(self.project_path,item)
                if os.path.isdir(sub) and os.path.isfile(os.path.join(sub,"app.xml")):
                    return sub
        except: pass
        return self.project_path

    def _do_build(self, cwd, callback=None):
        buildapp = os.path.join(SDK_TOOLS,"buildapp")
        if not os.path.isfile(buildapp):
            self.log(f"buildapp não encontrado: {buildapp}", "red")
            self.log("Instale o SDK em ~/os/sdk/tools/", "yellow")
            if callback: callback(False)
            return
        t0 = time.time()
        try:
            result = subprocess.run(
                ["bash", buildapp],
                cwd=cwd, capture_output=True, text=True, timeout=120
            )
            elapsed = round(time.time()-t0, 2)
            ok = result.returncode == 0
            full_output = result.stdout + result.stderr
            if result.stdout:
                for line in result.stdout.strip().splitlines():
                    self.log(line, "green" if ok else "orange")
            if result.stderr:
                for line in result.stderr.strip().splitlines():
                    self.log(line, "red" if not ok else "comment")
            if not ok:
                self.root.after(0, lambda o=full_output: self._parse_errors(o))
            self.build_history.append({
                "ts": time.strftime("%H:%M:%S"),
                "elapsed": elapsed, "ok": ok,
                "project": os.path.basename(cwd),
            })
            if ok:
                self.log(f"Build OK  ({elapsed}s)", "green")
                self._status(f"Build OK  {elapsed}s")
            else:
                self.log(f"Build falhou  (código {result.returncode})", "red")
                self._status("Build falhou")
            if callback: callback(ok)
        except subprocess.TimeoutExpired:
            self.log("Build timeout (>120s)", "red")
            if callback: callback(False)
        except Exception as ex:
            self.log(f"Erro: {ex}", "red")
            if callback: callback(False)

    def build(self):
        cwd = self._find_root()
        if not cwd:
            self.log("Nenhum projeto aberto. Use Arquivo → Abrir Projeto", "red"); return
        self.save_all()
        self.log(f"Build: {os.path.basename(cwd)}...", "yellow")
        self._status("Buildando...")
        threading.Thread(target=self._do_build, args=(cwd,), daemon=True).start()

    def build_deploy(self):
        cwd = self._find_root()
        if not cwd:
            self.log("Nenhum projeto aberto.", "red"); return
        self.save_all()
        self.log("Build + Deploy...", "yellow")
        self._status("Buildando...")

        def after(ok):
            if not ok: return
            build_dir = os.path.join(cwd, "build")
            jars = [f for f in os.listdir(build_dir) if f.endswith(".jar")] if os.path.isdir(build_dir) else []
            if not jars:
                self.log("Nenhum .jar gerado.", "red"); return
            jar = os.path.join(build_dir, jars[0])
            apps_dir = os.path.expanduser("~/os/system/apps")
            if not os.path.isdir(apps_dir):
                self.log(f"Pasta de apps não encontrada: {apps_dir}", "red"); return
            dest = os.path.join(apps_dir, jars[0])
            try:
                shutil.copy2(jar, dest)
                self.log(f"Deploy: {jars[0]} → {apps_dir}", "green")
                self.log("Para rodar: java -Djava.library.path=/system/lib -jar /system/apps/" + jars[0], "comment")
                self._status(f"Deploy OK: {jars[0]}")
            except Exception as ex:
                self.log(f"Erro no deploy: {ex}", "red")

        threading.Thread(target=self._do_build, args=(cwd, after), daemon=True).start()

    def show_permissions(self):
        cwd = self._find_root()
        if not cwd:
            messagebox.showinfo("Permissões", "Abra um projeto primeiro.")
            return
        xml_path = os.path.join(cwd, "app.xml")
        if not os.path.isfile(xml_path):
            messagebox.showinfo("Permissões", "app.xml não encontrado.")
            return

        with open(xml_path, "r") as f:
            xml = f.read()
        import re as _re
        current = _re.findall(r'<uses name="([^"]+)"', xml)

        c = self.c
        dlg = tk.Toplevel(self.root)
        dlg.title("Permissões do App")
        dlg.geometry("300x260")
        dlg.minsize(260, 220)
        dlg.configure(bg=c["bg"])
        dlg.grab_set()
        dlg.transient(self.root)

        bf = tk.Frame(dlg, bg=c["bg3"], pady=8)
        bf.pack(side=tk.BOTTOM, fill=tk.X)
        tk.Button(bf, text="Cancelar", bg=c["bg4"], fg=c["fg"],
                 font=("Segoe UI",10), relief=tk.FLAT, padx=12, pady=5,
                 cursor="hand2", command=dlg.destroy).pack(side=tk.RIGHT, padx=(4,10))

        def save_perms():
            selected = [p for p,v in perm_vars.items() if v.get()]
            perms_block = "\n".join(f'        <uses name="{p}"/>' for p in selected)
            new_xml = _re.sub(
                r'<permissions>.*?</permissions>',
                f'<permissions>\n{perms_block}\n    </permissions>',
                xml, flags=_re.DOTALL
            )
            with open(xml_path, "w") as f:
                f.write(new_xml)
            self.log(f"Permissões salvas: {', '.join(selected) or 'nenhuma'}", "green")
            dlg.destroy()

        tk.Button(bf, text="Salvar", bg=c["accent"], fg="#fff",
                 font=("Segoe UI",10,"bold"), relief=tk.FLAT, padx=12, pady=5,
                 cursor="hand2", command=save_perms).pack(side=tk.RIGHT, padx=4)

        tk.Frame(dlg, bg=c["border"], height=1).pack(side=tk.BOTTOM, fill=tk.X)

        frm = tk.Frame(dlg, bg=c["bg"])
        frm.pack(fill=tk.BOTH, expand=True, padx=20, pady=16)
        tk.Label(frm, text="Permissões", bg=c["bg"], fg=c["fg"],
                 font=("Segoe UI",11,"bold")).pack(anchor="w", pady=(0,10))

        perm_vars = {}
        for perm in ["DISPLAY","STORAGE","NETWORK","CAMERA","AUDIO","BLUETOOTH"]:
            v = tk.BooleanVar(value=(perm in current))
            tk.Checkbutton(frm, text=perm, variable=v,
                          bg=c["bg"], fg=c["fg"], selectcolor=c["bg4"],
                          activebackground=c["bg"], activeforeground=c["fg"],
                          font=("Segoe UI",10), cursor="hand2").pack(anchor="w", pady=3)
            perm_vars[perm] = v

    def open_app_xml(self):
        cwd = self._find_root()
        if not cwd:
            messagebox.showinfo("app.xml", "Abra um projeto primeiro.")
            return
        xml_path = os.path.join(cwd, "app.xml")
        if os.path.isfile(xml_path):
            self.open_file(xml_path)
        else:
            messagebox.showinfo("app.xml", "app.xml não encontrado.")

    def find_replace(self): FindDialog(self)
    def show_history(self): HistoryDialog(self)

    def _term_enter(self, event):
        line = self.terminal.get("insert linestart","insert lineend").strip()
        cmd = line.lstrip("$ ").strip()
        if not cmd:
            self.terminal.insert(tk.END,"\n$ ")
            self.terminal.see(tk.END)
            return "break"
        self._term_hist.append(cmd)
        self._term_idx = len(self._term_hist)
        def run_cmd():
            try:
                result = subprocess.run(cmd, shell=True, capture_output=True,
                    text=True, cwd=self.project_path or os.path.expanduser("~"), timeout=30)
                out = (result.stdout+result.stderr).rstrip() or "(sem saída)"
            except subprocess.TimeoutExpired:
                out = "timeout"
            except Exception as ex:
                out = str(ex)
            self.root.after(0, lambda: (
                self.terminal.insert(tk.END, "\n"+out+"\n$ "),
                self.terminal.see(tk.END)
            ))
        threading.Thread(target=run_cmd, daemon=True).start()
        return "break"

    def _term_up(self, event):
        if self._term_idx > 0:
            self._term_idx -= 1
            self.terminal.delete("insert linestart","insert lineend")
            self.terminal.insert("insert linestart","$ "+self._term_hist[self._term_idx])
        return "break"

    def _term_down(self, event):
        if self._term_idx < len(self._term_hist)-1:
            self._term_idx += 1
            self.terminal.delete("insert linestart","insert lineend")
            self.terminal.insert("insert linestart","$ "+self._term_hist[self._term_idx])
        else:
            self._term_idx = len(self._term_hist)
            self.terminal.delete("insert linestart","insert lineend")
            self.terminal.insert("insert linestart","$ ")
        return "break"

    def _clear_terminal(self):
        self.terminal.delete("1.0",tk.END)
        self.terminal.insert(tk.END,"$ ")

    # ── EMULADOR ──────────────────────────────────────
    def run_emulator(self):
        """Lança o QEMU com o OS."""
        if self._emulator_proc and self._emulator_proc.poll() is None:
            self.log("Emulador já está rodando.", "yellow")
            return
        run_sh = os.path.expanduser("~/os/tools/run.sh")
        if not os.path.isfile(run_sh):
            self.log(f"run.sh não encontrado: {run_sh}", "red")
            return
        self.log("Iniciando emulador...", "accent")
        self._status("Emulador iniciando...")
        try:
            self._emulator_proc = subprocess.Popen(
                ["bash", run_sh],
                cwd=os.path.dirname(run_sh),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True
            )
            def _read():
                for line in self._emulator_proc.stdout:
                    self.log(line.rstrip(), "comment")
                self.log("Emulador encerrado.", "yellow")
                self._status("Pronto")
            threading.Thread(target=_read, daemon=True).start()
            self._status("Emulador rodando")
        except Exception as ex:
            self.log(f"Erro ao iniciar emulador: {ex}", "red")

    def stop_emulator(self):
        if self._emulator_proc and self._emulator_proc.poll() is None:
            self._emulator_proc.terminate()
            self.log("Emulador encerrado.", "yellow")
            self._status("Pronto")
        else:
            self.log("Nenhum emulador rodando.", "comment")

    # ── MINIMAP ───────────────────────────────────────
    def _upd_minimap(self, ed):
        tab = self.notebook.select()
        path = None
        for p,(f,e,_) in self.tabs.items():
            if str(f) == str(tab) and e is ed:
                path = p
                break
        if path not in self._minimap_map:
            return
        mm = self._minimap_map[path]
        if not mm.winfo_ismapped():
            return
        mm.delete("all")
        try:
            content = ed.get("1.0", tk.END)
            lines = content.split("\n")
            h = mm.winfo_height() or 300
            w = mm.winfo_width() or 80
            total = max(len(lines), 1)
            lh = max(1, h / total)
            c = self.c
            for i, line in enumerate(lines):
                if not line.strip():
                    continue
                y = i * lh
                # cor por tipo de conteúdo
                stripped = line.strip()
                if stripped.startswith("//") or stripped.startswith("#"):
                    col = c["comment"]
                elif any(kw in stripped for kw in ["public","private","class","void","return","import"]):
                    col = c["keyword"]
                elif stripped.startswith('"') or stripped.startswith("'"):
                    col = c["string"]
                else:
                    col = c["fg2"]
                # largura proporcional ao tamanho da linha
                lw = min(w - 4, len(line) * 0.6)
                mm.create_rectangle(2, y, 2 + lw, y + max(lh, 1),
                                    fill=col, outline="")
            # viewport indicator
            try:
                top, bot2 = ed.yview()
                vy1 = top * h
                vy2 = bot2 * h
                mm.create_rectangle(0, vy1, w, vy2,
                                    fill="#ffffff", outline="", stipple="gray25")
            except:
                pass
        except Exception:
            pass

    def _minimap_click(self, event, ed, mm):
        h = mm.winfo_height() or 300
        frac = event.y / h
        ed.yview_moveto(frac)

    def toggle_minimap(self):
        self._minimap_visible = not self._minimap_visible
        tab = self.notebook.select()
        for path,(f,e,_) in self.tabs.items():
            if str(f) == str(tab) and path in self._minimap_map:
                mm = self._minimap_map[path]
                if self._minimap_visible:
                    mm.pack(side=tk.RIGHT, fill=tk.Y)
                else:
                    mm.pack_forget()

    # ── PAINEL DE ERROS ───────────────────────────────
    def _parse_errors(self, output):
        """Extrai erros do output do build."""
        import re
        self._errors = []
        self.error_list.delete(0, tk.END)
        # padrão javac: Arquivo.java:linha: error: mensagem
        pat = re.compile(r"([^:\n]+\.java):(\d+):\s*(error|warning):\s*(.+)")
        for m in pat.finditer(output):
            fname, line, kind, msg = m.groups()
            self._errors.append((fname.strip(), int(line), msg.strip()))
            icon = "✗" if kind == "error" else "⚠"
            self.error_list.insert(tk.END,
                f"  {icon}  {os.path.basename(fname.strip())}:{line}  {msg.strip()}")
            self.error_list.itemconfig(tk.END,
                fg=self.c["red"] if kind == "error" else self.c["yellow"])
        if self._errors:
            self.log(f"{len(self._errors)} erro(s) encontrado(s) — veja o painel Erros", "red")
            # mostra o painel se estiver oculto
            bot = self._error_frame.master
            if self._error_frame not in bot.panes():
                bot.add(self._error_frame, minsize=100)

    def _error_jump(self, event):
        """Duplo clique no erro — vai para o arquivo/linha."""
        sel = self.error_list.curselection()
        if not sel or sel[0] >= len(self._errors):
            return
        fname, line, _ = self._errors[sel[0]]
        # tenta encontrar o arquivo no projeto
        if self.project_path:
            for root2, dirs, files in os.walk(self.project_path):
                for f in files:
                    if f == os.path.basename(fname):
                        full = os.path.join(root2, f)
                        self.open_file(full)
                        if full in self.tabs:
                            _, ed, _ = self.tabs[full]
                            ed.mark_set(tk.INSERT, f"{line}.0")
                            ed.see(f"{line}.0")
                            # highlight da linha
                            ed.tag_remove("errline", "1.0", tk.END)
                            ed.tag_add("errline", f"{line}.0", f"{line}.end")
                            ed.tag_config("errline", background="#3a0000")
                        return

    def _clear_errors(self):
        self.error_list.delete(0, tk.END)
        self._errors = []

    def toggle_errors(self):
        self._errors_visible = not self._errors_visible
        bot = self._error_frame.master
        if self._errors_visible:
            if self._error_frame not in bot.panes():
                bot.add(self._error_frame, minsize=100)
        else:
            if self._error_frame in bot.panes():
                bot.forget(self._error_frame)

    # ── AUTOCOMPLETE ──────────────────────────────────
    JAVA_COMPLETIONS = sorted([
        # keywords
        "public","private","protected","static","final","class","interface",
        "extends","implements","void","return","new","import","package",
        "if","else","for","while","do","try","catch","finally","throw","throws",
        "switch","case","break","continue","null","true","false","this","super",
        # tipos
        "String","Integer","Long","Double","Boolean","List","ArrayList",
        "Map","HashMap","Object","Exception","Thread","System",
        # framework
        "Canvas","Paint","Window","View","TextView","Button","DDSClient",
        "loadFont","setBackgroundColor","setTextColor","setTextSize",
        "add","show","rgb","main",
        # métodos comuns
        "println","toString","equals","length","size","get","set","put",
        "contains","isEmpty","substring","indexOf","charAt","format",
    ])

    def _check_autocomplete(self, event, ed):
        """Chamado no KeyRelease — atualiza o popup."""
        if event.keysym in ("Escape","Left","Right","Up","Down","Tab",
                            "Home","End","Prior","Next","Delete","Return",
                            "Control_L","Control_R","Shift_L","Shift_R",
                            "Alt_L","Alt_R","Meta_L","Meta_R"):
            if event.keysym not in ("Up","Down","Return") or not self._autocomplete_win:
                self._hide_autocomplete()
            return
        word = self._current_word(ed)
        if len(word) >= 2:
            matches = [c for c in self.JAVA_COMPLETIONS
                       if c.startswith(word) and c != word]
            if matches:
                self._show_autocomplete(ed, matches[:10])
                return
        self._hide_autocomplete()

    def _trigger_autocomplete(self):
        tab = self.notebook.select()
        for p,(f,ed,_) in self.tabs.items():
            if str(f) == str(tab):
                word = self._current_word(ed)
                matches = [c for c in self.JAVA_COMPLETIONS if c.startswith(word)]
                if matches:
                    self._show_autocomplete(ed, matches[:10])
                return

    def _current_word(self, ed):
        try:
            import re
            line = ed.get("insert linestart", "insert")
            m = re.search(r"\w+$", line)
            return m.group() if m else ""
        except:
            return ""

    def _show_autocomplete(self, ed, matches):
        """Mostra popup usando place() dentro do editor — sem Toplevel, sem roubar foco."""
        self._hide_autocomplete()
        c = self.c
        try:
            x, y, _, h = ed.bbox(tk.INSERT)
        except:
            return

        popup = tk.Frame(ed, bg=c["bg3"], bd=1, relief=tk.FLAT,
                         highlightbackground=c["border"], highlightthickness=1)
        popup.place(x=x, y=y + h)

        lb = tk.Listbox(popup, bg=c["bg3"], fg=c["fg"],
                        font=("Consolas",10), borderwidth=0,
                        selectbackground=c["accent"],
                        highlightthickness=0, activestyle="none",
                        takefocus=False,
                        height=min(len(matches), 10),
                        width=22)
        lb.pack()
        for m in matches:
            lb.insert(tk.END, f"  {m}")
        lb.selection_set(0)

        self._autocomplete_win = popup
        self._autocomplete_lb  = lb
        self._autocomplete_ed  = ed

        # clique aplica e devolve foco
        lb.bind("<Button-1>", lambda e: self.root.after(1, lambda: self._ac_apply_click(e, ed)))

    def _ac_apply_click(self, event, ed):
        lb = self._autocomplete_lb
        if not lb: return
        idx = lb.nearest(event.y)
        lb.selection_clear(0, tk.END)
        lb.selection_set(idx)
        self._ac_apply(ed)

    def _ac_apply(self, ed):
        """Aplica o item selecionado."""
        lb = self._autocomplete_lb
        if not lb:
            return
        sel = lb.curselection()
        if not sel:
            return
        chosen = lb.get(sel[0]).strip()
        import re
        pos = ed.index(tk.INSERT)
        line_num = pos.split(".")[0]
        line_content = ed.get(f"{line_num}.0", pos)
        m = re.search(r"\w+$", line_content)
        if m:
            ed.delete(f"{line_num}.{m.start()}", tk.INSERT)
        ed.insert(tk.INSERT, chosen)
        self._hide_autocomplete()

    def _ac_move(self, delta):
        lb = self._autocomplete_lb
        if not lb: return
        cur = lb.curselection()
        idx = (cur[0] if cur else 0) + delta
        idx = max(0, min(lb.size()-1, idx))
        lb.selection_clear(0, tk.END)
        lb.selection_set(idx)
        lb.see(idx)

    def _hide_autocomplete(self):
        if self._autocomplete_win:
            try:
                self._autocomplete_win.place_forget()
                self._autocomplete_win.destroy()
            except:
                pass
            self._autocomplete_win = None
            self._autocomplete_lb  = None

    # ── IR PARA DEFINIÇÃO ─────────────────────────────
    def _goto_definition(self, event, ed, path):
        """Ctrl+Click — procura a definição da palavra clicada."""
        try:
            idx = ed.index(f"@{event.x},{event.y}")
            line_num = idx.split(".")[0]
            line = ed.get(f"{line_num}.0", f"{line_num}.end")
            col = int(idx.split(".")[1])
            import re
            # pega a palavra sob o cursor
            word = ""
            for m in re.finditer(r"\b\w+\b", line):
                if m.start() <= col <= m.end():
                    word = m.group()
                    break
            if not word or not self.project_path:
                return
            # procura em todos os .java do projeto
            for root2, dirs, files in os.walk(self.project_path):
                for f in files:
                    if not f.endswith(".java"):
                        continue
                    full = os.path.join(root2, f)
                    try:
                        src = open(full).read().splitlines()
                        for i, l in enumerate(src, 1):
                            if re.search(rf"\b(class|interface|void|int|String)\s+{re.escape(word)}\b", l):
                                self.open_file(full)
                                if full in self.tabs:
                                    _, ed2, _ = self.tabs[full]
                                    ed2.mark_set(tk.INSERT, f"{i}.0")
                                    ed2.see(f"{i}.0")
                                    ed2.tag_remove("defline","1.0",tk.END)
                                    ed2.tag_add("defline",f"{i}.0",f"{i}.end")
                                    ed2.tag_config("defline",background="#1a3a1a")
                                self.log(f"Definição: {f}:{i}", "accent")
                                return
                    except:
                        pass
            self.log(f"Definição de '{word}' não encontrada.", "comment")
        except Exception as ex:
            pass

    # ── GOTO LINE ─────────────────────────────────────
    def _goto_line(self):
        tab = self.notebook.select()
        ed = None
        for p,(f,e,_) in self.tabs.items():
            if str(f) == str(tab):
                ed = e; break
        if not ed: return
        c = self.c
        dlg = tk.Toplevel(self.root)
        dlg.title("Ir para linha")
        dlg.geometry("260x90")
        dlg.configure(bg=c["bg"])
        dlg.transient(self.root)
        dlg.grab_set()
        tk.Label(dlg, text="Linha:", bg=c["bg"], fg=c["fg2"],
                 font=("Segoe UI",10)).pack(pady=(14,4))
        v = tk.StringVar()
        e2 = tk.Entry(dlg, textvariable=v, bg=c["bg3"], fg=c["fg"],
                     font=("Consolas",12), insertbackground=c["cursor"],
                     relief=tk.FLAT, highlightthickness=1,
                     highlightbackground=c["border"])
        e2.pack(fill=tk.X, padx=20, ipady=5)
        e2.focus_set()
        def go(ev=None):
            try:
                n = int(v.get())
                ed.mark_set(tk.INSERT, f"{n}.0")
                ed.see(f"{n}.0")
                dlg.destroy()
            except: pass
        e2.bind("<Return>", go)
        dlg.bind("<Escape>", lambda e: dlg.destroy())

    # ── DUPLICATE LINE ────────────────────────────────
    def _on_ctrl_d(self, event):
        self._duplicate_line()
        return "break"

    def _duplicate_line(self):
        tab = self.notebook.select()
        for p,(f,ed,_) in self.tabs.items():
            if str(f) == str(tab):
                try:
                    pos = ed.index(tk.INSERT)
                    line_num = pos.split(".")[0]
                    line = ed.get(f"{line_num}.0", f"{line_num}.end")
                    # move cursor para o fim da linha antes de inserir
                    ed.mark_set(tk.INSERT, f"{line_num}.end")
                    ed.insert(tk.INSERT, "\n" + line)
                    # posiciona cursor na linha duplicada
                    new_ln = int(line_num) + 1
                    ed.mark_set(tk.INSERT, f"{new_ln}.end")
                    ed.see(tk.INSERT)
                except: pass
                return



    # ── SISTEMA DE TEMPLATES ──────────────────────────
    def show_templates(self):
        """Abre o painel de templates (Ctrl+T)."""
        c = self.c
        dlg = tk.Toplevel(self.root)
        dlg.title("Templates")
        dlg.geometry("820x560")
        dlg.minsize(700, 460)
        dlg.configure(bg=c["bg"])
        dlg.transient(self.root)
        dlg.grab_set()

        # ── Sidebar com lista de templates
        sidebar = tk.Frame(dlg, bg=c["bg2"], width=230)
        sidebar.pack(side=tk.LEFT, fill=tk.Y)
        sidebar.pack_propagate(False)

        tk.Label(sidebar, text="TEMPLATES", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",9,"bold")).pack(anchor="w", padx=12, pady=(10,4))
        tk.Frame(sidebar, bg=c["border"], height=1).pack(fill=tk.X)

        # ── Área de preview à direita
        right = tk.Frame(dlg, bg=c["bg"])
        right.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        # header do preview
        hdr = tk.Frame(right, bg=c["bg2"], pady=6)
        hdr.pack(fill=tk.X)
        name_lbl = tk.Label(hdr, text="", bg=c["bg2"], fg=c["fg"],
                            font=("Segoe UI",13,"bold"))
        name_lbl.pack(side=tk.LEFT, padx=14)
        desc_lbl = tk.Label(hdr, text="", bg=c["bg2"], fg=c["fg2"],
                            font=("Segoe UI",9), wraplength=400, justify=tk.LEFT)
        desc_lbl.pack(side=tk.LEFT, padx=4)

        # abas Tutorial / Código
        tab_frame = tk.Frame(right, bg=c["bg3"])
        tab_frame.pack(fill=tk.X)
        preview_nb = ttk.Notebook(tab_frame)
        preview_nb.pack(fill=tk.X)

        tut_frame = tk.Frame(preview_nb, bg=c["bg"])
        cod_frame = tk.Frame(preview_nb, bg=c["bg"])
        preview_nb.add(tut_frame, text="  📖 Tutorial  ")
        preview_nb.add(cod_frame, text="  💻 Código  ")

        tut_text = tk.Text(tut_frame, bg=c["bg"], fg=c["comment"],
                           font=("Consolas",10), borderwidth=0,
                           padx=12, pady=8, state=tk.DISABLED, wrap=tk.WORD)
        tut_text.pack(fill=tk.BOTH, expand=True)

        cod_text = tk.Text(cod_frame, bg=c["bg"], fg=c["fg"],
                           font=("Consolas",10), borderwidth=0,
                           padx=12, pady=8, state=tk.DISABLED)
        cod_text.pack(fill=tk.BOTH, expand=True)

        # ── botões
        btn_frame = tk.Frame(right, bg=c["bg2"], pady=6)
        btn_frame.pack(side=tk.BOTTOM, fill=tk.X)
        tk.Frame(btn_frame, bg=c["border"], height=1).pack(fill=tk.X, pady=(0,6))

        selected_tpl = [None]
        pkg = self._guess_package()

        def use_template():
            tpl = selected_tpl[0]
            if not tpl or not self.project_path:
                self.log("Abra um projeto antes de usar templates.", "yellow")
                dlg.destroy()
                return
            fname = tpl["filename"]
            # descobre pasta src
            src_dir = os.path.join(self.project_path, "src")
            if not os.path.isdir(src_dir):
                src_dir = self.project_path
            dest = os.path.join(src_dir, fname)
            if os.path.exists(dest):
                # sugere nome novo
                base, ext = os.path.splitext(fname)
                i = 2
                while os.path.exists(os.path.join(src_dir, f"{base}{i}{ext}")):
                    i += 1
                dest = os.path.join(src_dir, f"{base}{i}{ext}")
            code = tpl["code"].replace("{package}", pkg)
            with open(dest, "w", encoding="utf-8") as f:
                f.write(code)
            self._load_tree()
            self.open_file(dest)
            self.log(f"Template criado: {os.path.basename(dest)}", "green")
            dlg.destroy()

        tk.Button(btn_frame, text="✦ Usar Template",
                  bg=c["accent"], fg="#fff",
                  font=("Segoe UI",10,"bold"), relief=tk.FLAT,
                  padx=16, pady=5, cursor="hand2",
                  command=use_template).pack(side=tk.RIGHT, padx=12)
        tk.Button(btn_frame, text="Fechar",
                  bg=c["bg3"], fg=c["fg2"],
                  font=("Segoe UI",10), relief=tk.FLAT,
                  padx=12, pady=5, cursor="hand2",
                  command=dlg.destroy).pack(side=tk.RIGHT, padx=4)

        def select_tpl(tpl, btn_ref):
            selected_tpl[0] = tpl
            # reset botões
            for b in btn_refs:
                b.config(bg=c["bg2"])
            btn_ref.config(bg=c["bg3"])
            name_lbl.config(text=f"{tpl['icon']}  {tpl['name']}")
            desc_lbl.config(text=tpl["desc"])
            for txt, key in [(tut_text,"tutorial"),(cod_text,"code")]:
                txt.config(state=tk.NORMAL)
                txt.delete("1.0", tk.END)
                pkg_code = tpl[key].replace("{package}", pkg)
                txt.insert("1.0", pkg_code)
                txt.config(state=tk.DISABLED)

        # ── popular sidebar agrupada por categoria
        btn_refs = []
        cats = {}
        for tpl in self.TEMPLATES:
            cats.setdefault(tpl["category"], []).append(tpl)

        for cat, items in cats.items():
            tk.Label(sidebar, text=cat.upper(), bg=c["bg2"], fg=c["fg2"],
                     font=("Segoe UI",8,"bold")).pack(anchor="w", padx=12, pady=(10,2))
            for tpl in items:
                b = tk.Button(sidebar,
                              text=f"  {tpl['icon']}  {tpl['name']}",
                              bg=c["bg2"], fg=c["fg"],
                              font=("Segoe UI",9), relief=tk.FLAT,
                              anchor="w", cursor="hand2", padx=4, pady=5)
                btn_refs.append(b)
                b.config(command=lambda t=tpl, btn=b: select_tpl(t, btn))
                b.pack(fill=tk.X, padx=4, pady=1)

        # seleciona o primeiro
        if self.TEMPLATES:
            select_tpl(self.TEMPLATES[0], btn_refs[0])

    def _guess_package(self):
        """Tenta descobrir o package do projeto."""
        if not self.project_path:
            return "com.meuapp"
        # lê app.xml ou procura num .java existente
        app_xml = os.path.join(self.project_path, "app.xml")
        if os.path.isfile(app_xml):
            try:
                import xml.etree.ElementTree as ET
                tree = ET.parse(app_xml)
                pkg = tree.getroot().get("package","")
                if pkg: return pkg
            except: pass
        # fallback: lê primeiro .java encontrado
        for root2, dirs, files in os.walk(self.project_path):
            for f in files:
                if f.endswith(".java"):
                    try:
                        for line in open(os.path.join(root2,f)):
                            line = line.strip()
                            if line.startswith("package "):
                                return line[8:].rstrip(";").strip()
                    except: pass
        return "com.meuapp"

    # ── TEMPLATES ─────────────────────────────────────
    TEMPLATES = [
        {
            "name": "Activity — Tela Simples",
            "category": "Telas",
            "icon": "🖥",
            "desc": "Tela básica com Window e botão. Ponto de partida para qualquer tela.",
            "tutorial": """// TUTORIAL: Activity Básica
// ─────────────────────────────────────────────
// Uma Activity é uma tela do seu app.
// Ela estende Window (nossa classe base do framework).
//
// PASSOS:
//  1. O construtor cria os widgets com add()
//  2. Chame show() para exibir a janela
//  3. setLayout() define tamanho (largura, altura)
//
// DICA: Ctrl+D duplica uma linha, Ctrl+Z desfaz
""",
            "filename": "MinhaActivity.java",
            "code": """package {package};

import root.ui.Window;
import root.ui.TextView;
import root.ui.Button;
import root.ui.Paint;

public class MinhaActivity extends Window {

    public MinhaActivity() {
        setTitle("Minha Tela");
        setLayout(480, 800);
        setBackgroundColor(Paint.rgb(30, 30, 30));

        TextView titulo = new TextView();
        titulo.setText("Olá, mundo!");
        titulo.setTextSize(24);
        titulo.setTextColor(Paint.rgb(255, 255, 255));
        titulo.setPosition(40, 80);
        add(titulo);

        Button btn = new Button();
        btn.setText("Clique aqui");
        btn.setPosition(40, 160);
        btn.setSize(200, 50);
        btn.setOnClickListener(() -> {
            titulo.setText("Você clicou!");
        });
        add(btn);
    }

    public static void main(String[] args) {
        new MinhaActivity().show();
    }
}
"""
        },
        {
            "name": "Activity — Lista de Itens",
            "category": "Telas",
            "icon": "📋",
            "desc": "Tela com lista scrollável de itens. Aprenda a usar ListView.",
            "tutorial": """// TUTORIAL: Lista de Itens
// ─────────────────────────────────────────────
// ListView exibe uma lista de textos com scroll.
//
// PASSOS:
//  1. Crie um ListView com new ListView()
//  2. Adicione itens com addItem("texto")
//  3. setOnItemClickListener recebe o índice clicado
//
// DICA: Arrays.asList() facilita criar listas
""",
            "filename": "ListaActivity.java",
            "code": """package {package};

import root.ui.Window;
import root.ui.ListView;
import root.ui.TextView;
import root.ui.Paint;

public class ListaActivity extends Window {

    public ListaActivity() {
        setTitle("Lista");
        setLayout(480, 800);
        setBackgroundColor(Paint.rgb(25, 25, 25));

        TextView header = new TextView();
        header.setText("Minha Lista");
        header.setTextSize(20);
        header.setTextColor(Paint.rgb(100, 180, 255));
        header.setPosition(20, 20);
        add(header);

        ListView lista = new ListView();
        lista.setPosition(0, 70);
        lista.setSize(480, 680);
        lista.addItem("Item 1 — Toque para selecionar");
        lista.addItem("Item 2 — Deslize para ver mais");
        lista.addItem("Item 3 — Listas são fáceis!");
        lista.addItem("Item 4");
        lista.addItem("Item 5");
        lista.setOnItemClickListener((index) -> {
            header.setText("Selecionado: Item " + (index + 1));
        });
        add(lista);
    }

    public static void main(String[] args) {
        new ListaActivity().show();
    }
}
"""
        },
        {
            "name": "Activity — Botão com Ação",
            "category": "Telas",
            "icon": "🔘",
            "desc": "Aprenda eventos de botão, contador e atualização de texto na tela.",
            "tutorial": """// TUTORIAL: Botão com Ação
// ─────────────────────────────────────────────
// Este template ensina o básico de interação:
//
//  - setOnClickListener → lambda executado ao clicar
//  - Variáveis podem ser usadas dentro do listener
//  - setText() atualiza o texto dinamicamente
//
// EXPERIMENTE: Mude a cor do botão ao clicar usando
//   btn.setBackgroundColor(Paint.rgb(r, g, b))
""",
            "filename": "BotaoActivity.java",
            "code": """package {package};

import root.ui.Window;
import root.ui.Button;
import root.ui.TextView;
import root.ui.Paint;

public class BotaoActivity extends Window {

    private int contador = 0;

    public BotaoActivity() {
        setTitle("Contador");
        setLayout(480, 800);
        setBackgroundColor(Paint.rgb(20, 20, 35));

        TextView display = new TextView();
        display.setText("0");
        display.setTextSize(64);
        display.setTextColor(Paint.rgb(255, 255, 255));
        display.setPosition(200, 150);
        add(display);

        TextView label = new TextView();
        label.setText("cliques");
        label.setTextSize(16);
        label.setTextColor(Paint.rgb(150, 150, 150));
        label.setPosition(185, 240);
        add(label);

        Button btnAdd = new Button();
        btnAdd.setText("+1");
        btnAdd.setPosition(80, 380);
        btnAdd.setSize(140, 70);
        btnAdd.setOnClickListener(() -> {
            contador++;
            display.setText(String.valueOf(contador));
        });
        add(btnAdd);

        Button btnReset = new Button();
        btnReset.setText("Reset");
        btnReset.setPosition(260, 380);
        btnReset.setSize(140, 70);
        btnReset.setOnClickListener(() -> {
            contador = 0;
            display.setText("0");
        });
        add(btnReset);
    }

    public static void main(String[] args) {
        new BotaoActivity().show();
    }
}
"""
        },
        {
            "name": "Dialog / AlertDialog",
            "category": "Diálogos",
            "icon": "💬",
            "desc": "Janela de diálogo com confirmação. Útil para alertas e confirmações.",
            "tutorial": """// TUTORIAL: Dialog
// ─────────────────────────────────────────────
// Um Dialog é uma janela menor que aparece sobre a tela.
//
// PASSOS:
//  1. Estende Dialog em vez de Window
//  2. Use setModal(true) para bloquear a tela de baixo
//  3. dismiss() fecha o dialog
//
// DICA: Chame com new MeuDialog().show()
//       de dentro de qualquer Activity
""",
            "filename": "ConfirmarDialog.java",
            "code": """package {package};

import root.ui.Dialog;
import root.ui.TextView;
import root.ui.Button;
import root.ui.Paint;

public class ConfirmarDialog extends Dialog {

    public interface OnResultListener {
        void onResult(boolean confirmado);
    }

    private OnResultListener listener;

    public ConfirmarDialog(String mensagem, OnResultListener listener) {
        this.listener = listener;
        setTitle("Confirmar");
        setLayout(340, 200);
        setModal(true);
        setBackgroundColor(Paint.rgb(40, 40, 45));

        TextView msg = new TextView();
        msg.setText(mensagem);
        msg.setTextSize(15);
        msg.setTextColor(Paint.rgb(220, 220, 220));
        msg.setPosition(20, 30);
        add(msg);

        Button btnSim = new Button();
        btnSim.setText("Confirmar");
        btnSim.setPosition(20, 130);
        btnSim.setSize(130, 45);
        btnSim.setOnClickListener(() -> {
            if (listener != null) listener.onResult(true);
            dismiss();
        });
        add(btnSim);

        Button btnNao = new Button();
        btnNao.setText("Cancelar");
        btnNao.setPosition(190, 130);
        btnNao.setSize(130, 45);
        btnNao.setOnClickListener(() -> {
            if (listener != null) listener.onResult(false);
            dismiss();
        });
        add(btnNao);
    }

    // USO:
    // new ConfirmarDialog("Deseja sair?", (ok) -> {
    //     if (ok) System.exit(0);
    // }).show();
}
"""
        },
        {
            "name": "Fragment / View Customizada",
            "category": "Views",
            "icon": "🧩",
            "desc": "Componente reutilizável que pode ser embutido em qualquer Activity.",
            "tutorial": """// TUTORIAL: View Customizada
// ─────────────────────────────────────────────
// Uma View customizada é um componente que você
// cria uma vez e reutiliza em qualquer tela.
//
// PASSOS:
//  1. Estende View
//  2. Sobrescreva onDraw(Canvas c) para desenhar
//  3. Use invalidate() para redesenhar
//
// DICA: Perfeito para gráficos, gauges, cards, etc.
""",
            "filename": "CardView.java",
            "code": """package {package};

import root.ui.View;
import root.ui.Canvas;
import root.ui.Paint;
import root.ui.TextView;

public class CardView extends View {

    private String titulo = "Card";
    private String subtitulo = "Subtítulo";
    private int corFundo = Paint.rgb(45, 45, 55);
    private int corBorda = Paint.rgb(80, 80, 100);

    public CardView() {
        setSize(440, 100);
    }

    public void setTitulo(String titulo) {
        this.titulo = titulo;
        invalidate();
    }

    public void setSubtitulo(String sub) {
        this.subtitulo = sub;
        invalidate();
    }

    @Override
    public void onDraw(Canvas c) {
        // fundo arredondado
        Paint p = new Paint();
        p.setColor(corFundo);
        c.drawRoundRect(0, 0, getWidth(), getHeight(), 12, 12, p);

        // borda
        p.setColor(corBorda);
        p.setStyle(Paint.STROKE);
        p.setStrokeWidth(1);
        c.drawRoundRect(0, 0, getWidth(), getHeight(), 12, 12, p);

        // título
        p.setStyle(Paint.FILL);
        p.setColor(Paint.rgb(255, 255, 255));
        p.setTextSize(16);
        c.drawText(titulo, 16, 30, p);

        // subtítulo
        p.setColor(Paint.rgb(160, 160, 180));
        p.setTextSize(12);
        c.drawText(subtitulo, 16, 55, p);
    }

    // USO em uma Activity:
    // CardView card = new CardView();
    // card.setTitulo("Temperatura");
    // card.setSubtitulo("23°C — Sensação 21°C");
    // card.setPosition(20, 100);
    // add(card);
}
"""
        },
    ]
    def dark_theme(self):
        self.c = dict(DARK)
        self.log("Tema escuro — reinicie o IDE para aplicar","comment")

    def light_theme(self):
        self.c = dict(LIGHT)
        self.log("Tema claro — reinicie o IDE para aplicar","comment")

    def open_design(self, java_path):
        layout_path = os.path.join(
            os.path.dirname(os.path.dirname(java_path)), "res",
            os.path.basename(java_path).replace(".java", "_layout.xml")
        )
        design_key = f"__design__{java_path}"
        if design_key in self.tabs:
            self.notebook.select(self.tabs[design_key][0])
            return
        c = self.c
        frame = tk.Frame(self.notebook, bg=c["bg"], highlightthickness=0, bd=0)

        toolbar = tk.Frame(frame, bg=c["bg2"], pady=4, highlightthickness=0, bd=0)
        toolbar.pack(fill=tk.X)

        tk.Label(toolbar, text="Design  ✦", bg=c["bg2"], fg=c["accent"],
                 font=("Segoe UI",9,"bold")).pack(side=tk.LEFT, padx=10)

        tk.Label(toolbar, text="W:", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",9)).pack(side=tk.LEFT, padx=(12,2))
        w_var = tk.StringVar(value="400")
        tk.Entry(toolbar, textvariable=w_var, width=5, bg=c["bg3"], fg=c["fg"],
                font=("Consolas",9), relief=tk.FLAT,
                insertbackground=c["cursor"]).pack(side=tk.LEFT)

        tk.Label(toolbar, text="H:", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",9)).pack(side=tk.LEFT, padx=(8,2))
        h_var = tk.StringVar(value="300")
        tk.Entry(toolbar, textvariable=h_var, width=5, bg=c["bg3"], fg=c["fg"],
                font=("Consolas",9), relief=tk.FLAT,
                insertbackground=c["cursor"]).pack(side=tk.LEFT)

        def apply_size():
            try:
                w = int(w_var.get()); h = int(h_var.get())
                canvas.config(width=w, height=h)
                canvas_bg.config(width=w)
            except ValueError:
                pass

        tk.Button(toolbar, text="Aplicar", bg=c["bg4"], fg=c["fg"],
                 font=("Segoe UI",8), relief=tk.FLAT, padx=8,
                 cursor="hand2", command=apply_size).pack(side=tk.LEFT, padx=6)

        tk.Frame(toolbar, bg=c["border"], width=1).pack(side=tk.LEFT, fill=tk.Y, padx=8)

        def save_xml():
            editor = VisualEditor._instances.get(design_key)
            if editor: editor.save_layout(layout_path)
            self.log(f"Layout salvo: {os.path.basename(layout_path)}", "green")
            self._load_tree()

        tk.Button(toolbar, text="💾 Salvar Layout", bg=c["accent"], fg="#fff",
                 font=("Segoe UI",8,"bold"), relief=tk.FLAT, padx=10,
                 cursor="hand2", command=save_xml).pack(side=tk.LEFT)

        tk.Button(toolbar, text="< Código", bg=c["bg4"], fg=c["fg2"],
                 font=("Segoe UI",8), relief=tk.FLAT, padx=8,
                 cursor="hand2",
                 command=lambda: (self.notebook.forget(frame),
                                  self.tabs.pop(design_key, None),
                                  self.open_file(java_path))
                 ).pack(side=tk.RIGHT, padx=10)

        tk.Frame(frame, bg=c["border"], height=1).pack(fill=tk.X)

        pane = tk.PanedWindow(frame, orient=tk.HORIZONTAL,
                              bg=c["border"], sashwidth=3, sashrelief=tk.FLAT)
        pane.pack(fill=tk.BOTH, expand=True)

        comp_frame = tk.Frame(pane, bg=c["bg2"], width=160)
        comp_frame.pack_propagate(False)
        tk.Label(comp_frame, text="  COMPONENTES", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8,"bold")).pack(fill=tk.X, pady=(8,4))
        tk.Frame(comp_frame, bg=c["border"], height=1).pack(fill=tk.X)
        pane.add(comp_frame, minsize=140)

        COMPONENTS = [
            # ── Text & Input ──────────────────────────────────────
            ("TextView",              "#569cd6", "T"),
            ("EditText",              "#dcdcaa", "✎"),
            ("AutoCompleteTextView",  "#dcdcaa", "✎▽"),
            ("SearchView",            "#569cd6", "⌕"),
            ("TextClock",             "#9cdcfe", "⏱"),
            # ── Buttons ───────────────────────────────────────────
            ("Button",                "#4ec9b0", "B"),
            ("ImageButton",           "#c586c0", "🖼B"),
            ("FloatingActionButton",  "#007acc", "⊕"),
            ("ToggleButton",          "#ce9178", "⇆"),
            # ── Selection ─────────────────────────────────────────
            ("CheckBox",              "#ce9178", "☑"),
            ("RadioButton",           "#b5cea8", "◉"),
            ("Switch",                "#f44747", "⇌"),
            # ── Range & Progress ──────────────────────────────────
            ("SeekBar",               "#6a9955", "⇔"),
            ("ProgressBar",           "#007acc", "▬"),
            ("RatingBar",             "#dcdcaa", "★"),
            ("NumberPicker",          "#9cdcfe", "±"),
            # ── Pickers ───────────────────────────────────────────
            ("TimePicker",            "#c586c0", "🕐"),
            ("DatePicker",            "#c586c0", "📅"),
            # ── Lists & Grids ─────────────────────────────────────
            ("ListView",              "#569cd6", "≡"),
            ("GridView",              "#569cd6", "⊞"),
            ("Spinner",               "#c586c0", "▽"),
            # ── Scroll ────────────────────────────────────────────
            ("ScrollView",            "#858585", "↕"),
            ("HorizontalScrollView",  "#858585", "↔"),
            # ── Images & Media ────────────────────────────────────
            ("ImageView",             "#c586c0", "🖼"),
            # ── Layout ────────────────────────────────────────────
            ("View",                  "#858585", "▪"),
            ("LinearLayout",          "#858585", "║"),
            ("FrameLayout",           "#858585", "⬚"),
            ("CardView",              "#6a9955", "▭"),
            # ── Navigation ────────────────────────────────────────
            ("Toolbar",               "#007acc", "▬T"),
            ("TabView",               "#569cd6", "⊟"),
            ("BottomNavigationBar",   "#007acc", "⊟B"),
            ("NavigationDrawer",      "#4ec9b0", "☰"),
            ("ViewPager",             "#569cd6", "◁▷"),
            ("StatusBar",             "#858585", "▬S"),
            # ── Overlays & Feedback ───────────────────────────────
            ("AlertDialog",           "#f44747", "⚠"),
            ("BottomSheet",           "#ce9178", "⬆"),
            ("PopupMenu",             "#dcdcaa", "☰P"),
            ("Tooltip",               "#6a9955", "💬"),
            ("Snackbar",              "#4ec9b0", "▬✉"),
            # ── Decorative ────────────────────────────────────────
            ("Divider",               "#858585", "─"),
            ("Space",                 "#858585", "□"),
            ("Badge",                 "#f44747", "●"),
            ("Chip",                  "#569cd6", "⬭"),
            ("CircleView",            "#c586c0", "●"),
            ("Accordion",             "#6a9955", "▼≡"),
        ]

        comp_list_frame = comp_frame  # scroll gerenciado internamente pelo VisualEditor

        canvas_outer = tk.Frame(pane, bg=c["bg3"], highlightthickness=0, bd=0)
        pane.add(canvas_outer, minsize=300)

        canvas_bg = tk.Frame(canvas_outer, bg=c["bg3"], highlightthickness=0, bd=0)
        canvas_bg.pack(fill=tk.BOTH, expand=True)

        # sombra simulada sem glass
        shadow_outer = tk.Frame(canvas_bg, bg="#111111", bd=0)
        shadow_outer.pack(padx=24, pady=24)

        canvas = tk.Canvas(shadow_outer, bg="#ffffff", highlightthickness=0,
                           width=400, height=300)
        canvas.pack(padx=2, pady=2)

        def _update_scrollregion(e=None):
            canvas.configure(scrollregion=(0, 0, canvas.winfo_width(), canvas.winfo_height()))
        canvas.bind("<Configure>", _update_scrollregion)

        prop_frame = tk.Frame(pane, bg=c["bg2"], width=200)
        prop_frame.pack_propagate(False)
        tk.Label(prop_frame, text="  PROPERTIES", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8,"bold")).pack(fill=tk.X, pady=(8,4))
        tk.Frame(prop_frame, bg=c["border"], height=1).pack(fill=tk.X)
        pane.add(prop_frame, minsize=180)

        editor = VisualEditor(canvas, comp_list_frame, prop_frame,
                              COMPONENTS, c, layout_path, self)
        VisualEditor._instances[design_key] = editor

        # botões de toggle na toolbar
        def tb_btn(text, cmd):
            tk.Button(toolbar, text=text, bg=c["bg4"], fg=c["fg"],
                     font=("Segoe UI",8), relief=tk.FLAT, padx=6, pady=2,
                     cursor="hand2", command=cmd).pack(side=tk.LEFT, padx=2)

        tk.Frame(toolbar, bg=c["border"], width=1).pack(side=tk.LEFT, fill=tk.Y, padx=4)
        tb_btn("⊞",  editor._toggle_grid)
        tb_btn("◑",  editor._toggle_theme)
        tb_btn("📐", lambda: setattr(editor, "show_ruler", not editor.show_ruler) or editor._redraw())

        # DPI selector
        tk.Frame(toolbar, bg=c["border"], width=1).pack(side=tk.LEFT, fill=tk.Y, padx=4)
        tk.Label(toolbar, text="DPI:", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8)).pack(side=tk.LEFT, padx=(4,2))
        dpi_var = tk.StringVar(value="160")
        dpi_menu = tk.OptionMenu(toolbar, dpi_var,
                                  "120 (ldpi)", "160 (mdpi)", "196 (Root Zero)",
                                  "240 (hdpi)", "320 (xhdpi)", "480 (xxhdpi)")
        dpi_menu.config(bg=c["bg4"], fg=c["fg"], font=("Segoe UI",8),
                       relief=tk.FLAT, highlightthickness=0, padx=4)
        dpi_menu["menu"].config(bg=c["bg3"], fg=c["fg"], font=("Segoe UI",8))
        dpi_menu.pack(side=tk.LEFT)

        def on_dpi_change(*_):
            val = dpi_var.get()
            dpi = int(val.split()[0])
            editor.CANVAS_DPI = dpi
            if editor.ide:
                editor.ide.log(f"DPI: {dpi} ({editor._px_to_dp(100)}dp = 100px)", "accent")
            editor._redraw()

        dpi_var.trace_add("write", on_dpi_change)

        lbl = os.path.basename(java_path).replace(".java","")
        self.notebook.add(frame, text=f"  ✦ {lbl}  ")
        self.notebook.select(frame)
        self.tabs[design_key] = (frame, None, None)
        self.log(f"Design: {lbl} — layout em {os.path.basename(layout_path)}", "accent")


# ══════════════════════════════════════════════════════════
#  VISUAL EDITOR ENGINE
# ══════════════════════════════════════════════════════════
class VisualEditor:
    _instances = {}

    def __init__(self, canvas, comp_panel, prop_panel, components, colors, layout_path, ide=None):
        self._prop_panel = prop_panel
        self._tree_widget = None
        self.canvas = canvas
        self.prop_panel = prop_panel
        self.c = colors
        self.layout_path = layout_path
        self.ide = ide
        self.widgets = []
        self.selected = None
        self._action  = None
        self._anchor_root_x = 0
        self._anchor_root_y = 0
        self._anchor_canvas_x = 0
        self._anchor_canvas_y = 0
        self._anchor_wd = {}
        self._dragging = False

        # ── resistência de resize para MP/WC ──────────────────────
        self._resist_timer  = None
        self._resist_handle = None
        self._guidelines    = []  # linhas de alinhamento

        # ── multi-seleção ──────────────────────────────────────────
        self.selected_many  = []    # lista de widgets selecionados
        self._multi_drag_origins = {}  # id->pos no início do drag

        # ── zoom ──────────────────────────────────────────────────
        self._zoom          = 1.0   # fator de zoom atual
        self._zoom_offset_x = 0
        self._zoom_offset_y = 0

        # ── grid visual ───────────────────────────────────────────
        self.show_grid      = False

        # ── régua ─────────────────────────────────────────────────
        self.show_ruler     = True
        self.RULER_SIZE     = 16    # px

        # ── tema de preview ───────────────────────────────────────
        self.preview_theme  = "light"  # "light" ou "dark"

        # ── minimap ───────────────────────────────────────────────
        self._minimap_canvas = None

        # ── undo/redo ──────────────────────────────────────────────
        self._history = []      # lista de snapshots JSON
        self._future  = []      # redo stack
        self._clipboard = None  # widget copiado

        # ── snap ──────────────────────────────────────────────────
        self.snap_grid = 16     # px — 0 = desligado

        self._build_comp_panel(comp_panel, components)
        self._build_prop_panel()
        self._canvas_bindings()

        if os.path.isfile(layout_path):
            self._load_layout(layout_path)

    def _build_comp_panel(self, panel, components):
        c = self.c

        # ── scroll container ──────────────────────────────────────
        outer = tk.Frame(panel, bg=c["bg2"])
        outer.pack(fill=tk.BOTH, expand=True)

        sb = tk.Scrollbar(outer, orient=tk.VERTICAL, width=6,
                          bg=c["bg3"], troughcolor=c["bg2"],
                          relief=tk.FLAT, bd=0)
        sb.pack(side=tk.RIGHT, fill=tk.Y)

        cv2 = tk.Canvas(outer, bg=c["bg2"], highlightthickness=0,
                        yscrollcommand=sb.set, bd=0)
        cv2.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sb.config(command=cv2.yview)

        inner = tk.Frame(cv2, bg=c["bg2"])
        inner.columnconfigure(0, weight=1)
        win_id = cv2.create_window(0, 0, window=inner, anchor="nw")

        def _refresh_scroll(e=None):
            cv2.configure(scrollregion=cv2.bbox("all"))
            cv2.itemconfig(win_id, width=cv2.winfo_width())

        inner.bind("<Configure>", _refresh_scroll)
        cv2.bind("<Configure>",   lambda e: cv2.itemconfig(win_id, width=e.width))

        def _scroll(e):
            cv2.yview_scroll(
                int(-1*(e.delta/120)) if e.delta else (-1 if e.num==4 else 1),
                "units")
            return "break"

        def _bind_scroll(w):
            w.bind("<MouseWheel>", _scroll)
            w.bind("<Button-4>",   _scroll)
            w.bind("<Button-5>",   _scroll)
            for ch in w.winfo_children():
                _bind_scroll(ch)

        _bind_scroll(cv2)
        _bind_scroll(inner)

        # ── definição dos grupos ──────────────────────────────────
        GROUPS = [
            ("Text & Input",  ["TextView","EditText","AutoCompleteTextView",
                               "SearchView","TextClock"]),
            ("Buttons",       ["Button","ImageButton","FloatingActionButton",
                               "ToggleButton"]),
            ("Selection",     ["CheckBox","RadioButton","Switch"]),
            ("Range",         ["SeekBar","ProgressBar","RatingBar","NumberPicker"]),
            ("Pickers",       ["TimePicker","DatePicker"]),
            ("Lists",         ["ListView","GridView","Spinner"]),
            ("Scroll",        ["ScrollView","HorizontalScrollView"]),
            ("Media",         ["ImageView"]),
            ("Layout",        ["View","LinearLayout","FrameLayout","CardView"]),
            ("Navigation",    ["Toolbar","TabView","BottomNavigationBar",
                               "NavigationDrawer","ViewPager","StatusBar"]),
            ("Overlays",      ["AlertDialog","BottomSheet","PopupMenu",
                               "Tooltip","Snackbar"]),
            ("Decorative",    ["Divider","Space","Badge","Chip",
                               "CircleView","Accordion"]),
        ]

        comp_map = {name: color for name, color, icon in components}

        # restaurar estado dos grupos da sessão (padrão = fechado)
        import json as _j
        saved_groups = {}
        try:
            with open(os.path.expanduser("~/.rootide_session.json")) as _f:
                saved_groups = _j.load(_f).get("comp_groups", {})
        except:
            pass

        self._group_open = {}

        def _save_groups():
            try:
                _p = os.path.expanduser("~/.rootide_session.json")
                _s = {}
                try:
                    with open(_p) as _f2: _s = _j.load(_f2)
                except: pass
                _s["comp_groups"] = dict(self._group_open)
                with open(_p,"w") as _f2: _j.dump(_s,_f2,indent=2)
            except: pass

        # cada grupo usa duas linhas de grid fixas: hdr na par, items na ímpar
        for gi, (title, names) in enumerate(GROUPS):
            row_hdr   = gi * 2
            row_items = gi * 2 + 1

            is_open = saved_groups.get(title, False)
            self._group_open[title] = is_open

            # ── cabeçalho ─────────────────────────────────────────
            hdr = tk.Frame(inner, bg=c["bg3"], cursor="hand2")
            hdr.grid(row=row_hdr, column=0, sticky="ew", pady=(3,0))

            arrow_var = tk.StringVar(value="▾" if is_open else "▸")
            arrow_lbl = tk.Label(hdr, textvariable=arrow_var,
                                 bg=c["bg3"], fg=c["fg2"],
                                 font=("Segoe UI",8), width=2)
            arrow_lbl.pack(side=tk.LEFT, padx=(6,2), pady=4)
            tk.Label(hdr, text=title.upper(), bg=c["bg3"], fg=c["fg2"],
                     font=("Segoe UI",7,"bold")).pack(side=tk.LEFT, pady=4)

            # ── container dos itens ───────────────────────────────
            items_frame = tk.Frame(inner, bg=c["bg2"])
            # grid sempre reserva a linha — só mostrar/ocultar com rowconfigure
            items_frame.grid(row=row_items, column=0, sticky="ew")
            if not is_open:
                inner.rowconfigure(row_items, minsize=0)
                items_frame.grid_remove()   # oculta mas mantém posição

            # ── toggle ────────────────────────────────────────────
            def toggle(e=None, t=title, f=items_frame,
                       av=arrow_var, ri=row_items):
                self._group_open[t] = not self._group_open[t]
                if self._group_open[t]:
                    f.grid()          # recoloca na mesma linha de antes
                    av.set("▾")
                else:
                    f.grid_remove()   # remove mas lembra a linha
                    av.set("▸")
                _refresh_scroll()
                _save_groups()

            for w in (hdr, arrow_lbl):
                w.bind("<ButtonRelease-1>", toggle)
                w.bind("<Enter>", lambda e, h=hdr: h.config(bg=c["bg4"]))
                w.bind("<Leave>", lambda e, h=hdr: h.config(bg=c["bg3"]))
                _bind_scroll(w)

            # ── itens do grupo ────────────────────────────────────
            for name in names:
                if name not in comp_map:
                    continue
                color = comp_map[name]

                row = tk.Frame(items_frame, bg=c["bg2"], cursor="hand2")
                row.pack(fill=tk.X)

                lbl = tk.Label(row, text=f"  {name}", bg=c["bg2"], fg=c["fg"],
                               font=("Segoe UI",9), anchor="w", cursor="hand2")
                lbl.pack(side=tk.LEFT, fill=tk.X, expand=True,
                         pady=5, padx=(12,4))

                def on_enter(e, r=row, l=lbl):
                    r.config(bg=c["bg3"]); l.config(bg=c["bg3"])
                def on_leave(e, r=row, l=lbl):
                    r.config(bg=c["bg2"]); l.config(bg=c["bg2"])
                def on_click(e, n=name, col=color):
                    self._add_widget(n, col)

                for w in (row, lbl):
                    w.bind("<Enter>",           on_enter)
                    w.bind("<Leave>",           on_leave)
                    w.bind("<ButtonRelease-1>",  on_click)
                    w.bind("<MouseWheel>",       _scroll)
                    w.bind("<Button-4>",         _scroll)
                    w.bind("<Button-5>",         _scroll)

        tk.Frame(inner, bg=c["bg2"], height=8).grid(
            row=len(GROUPS)*2, column=0, sticky="ew")

        self._comp_bind_scroll = _bind_scroll
        self._comp_inner       = inner

    def _build_prop_panel(self):
        # painel de árvore de hierarquia acima do prop panel
        c = self.c
        tree_frame = tk.Frame(self._prop_panel, bg=c["bg2"])
        tree_frame.pack(fill=tk.X)
        tk.Label(tree_frame, text="  ÁRVORE", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",7,"bold")).pack(anchor="w", padx=4, pady=(6,2))
        tk.Frame(tree_frame, bg=c["border"], height=1).pack(fill=tk.X)

        import tkinter.ttk as _ttk
        style = _ttk.Style()
        style.configure("Tree.Treeview",
                        background=c["bg2"], foreground=c["fg"],
                        fieldbackground=c["bg2"], borderwidth=0,
                        rowheight=18, font=("Segoe UI",8))
        style.map("Tree.Treeview",
                  background=[("selected", c["selbg"])],
                  foreground=[("selected", "#ffffff")])

        self._tree_widget = _ttk.Treeview(tree_frame, style="Tree.Treeview",
                                           show="tree", height=6,
                                           selectmode="browse")
        self._tree_widget.pack(fill=tk.X, padx=4, pady=4)

        def on_tree_select(e):
            sel = self._tree_widget.selection()
            if not sel:
                return
            pyid = self._tree_widget.item(sel[0], "values")
            if pyid:
                wd = self._find_by_pyid(int(pyid[0]))
                if wd:
                    self.selected = wd
                    self._show_props(wd)
                    self._redraw()

        self._tree_widget.bind("<<TreeviewSelect>>", on_tree_select)
        tk.Frame(tree_frame, bg=c["border"], height=1).pack(fill=tk.X)
        tk.Label(self._prop_panel, text="  PROPERTIES", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",7,"bold")).pack(anchor="w", padx=4, pady=(6,2))
        tk.Frame(self._prop_panel, bg=c["border"], height=1).pack(fill=tk.X)

        # minimap
        tk.Label(self._prop_panel, text="  MINIMAP", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",7,"bold")).pack(anchor="w", padx=4, pady=(6,2))
        tk.Frame(self._prop_panel, bg=c["border"], height=1).pack(fill=tk.X)
        self._minimap_canvas = tk.Canvas(self._prop_panel, bg="#1a1a1a",
                                          height=80, highlightthickness=0)
        self._minimap_canvas.pack(fill=tk.X, padx=4, pady=4)
        tk.Frame(self._prop_panel, bg=c["border"], height=1).pack(fill=tk.X)

        # frame interno de propriedades
        self._prop_vars = {}
        self._prop_frame_inner = tk.Frame(self._prop_panel, bg=c["bg2"])
        self._prop_frame_inner.pack(fill=tk.BOTH, expand=True, padx=8, pady=8)
        self._show_no_selection()

    def _build_prop_panel_UNUSED(self):
        c = self.c
        self._prop_vars = {}
        self._prop_frame_inner = tk.Frame(self.prop_panel, bg=c["bg2"])
        self._prop_frame_inner.pack(fill=tk.BOTH, expand=True, padx=8, pady=8)
        self._show_no_selection()

    def _show_no_selection(self):
        for w in self._prop_frame_inner.winfo_children():
            w.destroy()
        c = self.c
        tk.Label(self._prop_frame_inner,
                 text="Selecione um\ncomponente",
                 bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",9), justify=tk.CENTER).pack(pady=20)

    def _show_props(self, widget_data):
        for w in self._prop_frame_inner.winfo_children():
            w.destroy()
        c = self.c
        self._prop_vars = {}

        def prop_row(key, label, value):
            row = tk.Frame(self._prop_frame_inner, bg=c["bg2"])
            row.pack(fill=tk.X, pady=2)
            tk.Label(row, text=label, bg=c["bg2"], fg=c["fg2"],
                     font=("Segoe UI",8), width=8, anchor="w").pack(side=tk.LEFT, padx=(8,4))
            var = tk.StringVar(value=str(value))
            e = tk.Entry(row, textvariable=var, bg=c["bg3"], fg=c["fg"],
                        font=("Consolas",9), relief=tk.FLAT,
                        insertbackground=c["cursor"], width=10)
            e.pack(side=tk.LEFT, fill=tk.X, expand=True, ipady=4, padx=(0,8))
            self._prop_vars[key] = var
            var.trace_add("write", lambda *_: self._apply_props(widget_data))
            return var

        def dim_row(key, label, value):
            """Linha com entry + botões match_parent / wrap_content."""
            row = tk.Frame(self._prop_frame_inner, bg=c["bg2"])
            row.pack(fill=tk.X, pady=2)
            tk.Label(row, text=label, bg=c["bg2"], fg=c["fg2"],
                     font=("Segoe UI",8), width=8, anchor="w").pack(side=tk.LEFT, padx=(8,4))
            var = tk.StringVar(value=str(value))
            e = tk.Entry(row, textvariable=var, bg=c["bg3"], fg=c["fg"],
                        font=("Consolas",9), relief=tk.FLAT,
                        insertbackground=c["cursor"], width=6)
            e.pack(side=tk.LEFT, ipady=4)
            tk.Button(row, text="MP", bg=c["bg4"], fg=c["fg2"],
                     font=("Segoe UI",7), relief=tk.FLAT, padx=3,
                     cursor="hand2",
                     command=lambda v=var: v.set("match_parent")).pack(side=tk.LEFT, padx=1)
            tk.Button(row, text="WC", bg=c["bg4"], fg=c["fg2"],
                     font=("Segoe UI",7), relief=tk.FLAT, padx=3,
                     cursor="hand2",
                     command=lambda v=var: v.set("wrap_content")).pack(side=tk.LEFT, padx=1)
            # botão reset volta para número
            def _reset(v=var, wd=widget_data, k=key):
                current = wd.get(k, 80)
                if isinstance(current, str) and not current.isdigit():
                    v.set("80" if k == "w" else "40")
                else:
                    v.set(str(current))
            tk.Button(row, text="px", bg=c["bg4"], fg=c["fg2"],
                     font=("Segoe UI",7), relief=tk.FLAT, padx=3,
                     cursor="hand2",
                     command=_reset).pack(side=tk.LEFT, padx=(1,8))
            self._prop_vars[key] = var
            var.trace_add("write", lambda *_: self._apply_props(widget_data))
            return var

        tk.Label(self._prop_frame_inner,
                 text=widget_data["type"], bg=c["bg2"], fg=c["accent"],
                 font=("Segoe UI",10,"bold")).pack(anchor="w", padx=8, pady=(8,6))

        prop_row("id",   "id",     widget_data.get("id","view1"))
        prop_row("x",    "x",      widget_data["x"])
        prop_row("y",    "y",      widget_data["y"])
        dim_row("w",    "width",  widget_data["w"])
        dim_row("h",    "height", widget_data["h"])

        # orientation para LinearLayout
        if widget_data["type"] == "LinearLayout":
            prop_row("orientation", "orient", widget_data.get("orientation", "vertical"))

        TEXT_TYPES = ("TextView","Button","EditText","CheckBox","RadioButton",
                      "Switch","ToggleButton","AutoCompleteTextView","SearchView",
                      "Toolbar","Chip","Badge","CircleView","FloatingActionButton",
                      "Tooltip","Snackbar","TextClock")
        if widget_data["type"] in TEXT_TYPES:
            prop_row("text", "text", widget_data.get("text", widget_data["type"]))

        # campos de cor com picker
        def color_row(key, label, value):
            row = tk.Frame(self._prop_frame_inner, bg=c["bg2"])
            row.pack(fill=tk.X, pady=2)
            tk.Label(row, text=label, bg=c["bg2"], fg=c["fg2"],
                     font=("Segoe UI",8), width=8, anchor="w").pack(side=tk.LEFT, padx=(8,4))
            var = tk.StringVar(value=str(value))
            # preview de cor
            swatch = tk.Label(row, bg=value if value.startswith("#") else "#ffffff",
                              width=2, relief=tk.FLAT)
            swatch.pack(side=tk.LEFT, padx=(0,2))
            e = tk.Entry(row, textvariable=var, bg=c["bg3"], fg=c["fg"],
                        font=("Consolas",9), relief=tk.FLAT,
                        insertbackground=c["cursor"], width=8)
            e.pack(side=tk.LEFT, fill=tk.X, expand=True, ipady=4)
            tk.Button(row, text="🎨", bg=c["bg4"], fg=c["fg"],
                     font=("Segoe UI",9), relief=tk.FLAT, padx=2,
                     cursor="hand2",
                     command=lambda k=key,v=var: self._open_color_picker(k,v)
                     ).pack(side=tk.LEFT, padx=(2,8))
            def update_swatch(*_):
                col = var.get()
                try:
                    swatch.config(bg=col)
                except: pass
            var.trace_add("write", lambda *_: (self._apply_props(widget_data), update_swatch()))
            self._prop_vars[key] = var
            return var

        color_row("bg", "bg", widget_data.get("bg","#2d2d30"))
        color_row("fg", "fg", widget_data.get("fg","#d4d4d4"))

        # size com preview de fonte
        size_row = tk.Frame(self._prop_frame_inner, bg=c["bg2"])
        size_row.pack(fill=tk.X, pady=2)
        tk.Label(size_row, text="size", bg=c["bg2"], fg=c["fg2"],
                 font=("Segoe UI",8), width=8, anchor="w").pack(side=tk.LEFT, padx=(8,4))
        size_var = tk.StringVar(value=str(widget_data.get("size","14")))
        size_entry = tk.Entry(size_row, textvariable=size_var, bg=c["bg3"], fg=c["fg"],
                    font=("Consolas",9), relief=tk.FLAT,
                    insertbackground=c["cursor"], width=4)
        size_entry.pack(side=tk.LEFT, ipady=4)
        preview_lbl = tk.Label(size_row, text="Aa", bg=c["bg2"], fg=c["fg"],
                               font=("Segoe UI", int(widget_data.get("size","14") or 14)))
        preview_lbl.pack(side=tk.LEFT, padx=8)
        def update_font_preview(*_):
            try:
                sz = max(6, min(32, int(size_var.get() or 14)))
                preview_lbl.config(font=("Segoe UI", sz))
            except: pass
        size_var.trace_add("write", lambda *_: (self._apply_props(widget_data), update_font_preview()))
        self._prop_vars["size"] = size_var

        # lock checkbox
        lock_var = tk.BooleanVar(value=bool(widget_data.get("locked", False)))
        lock_row = tk.Frame(self._prop_frame_inner, bg=c["bg2"])
        lock_row.pack(fill=tk.X, pady=2)
        tk.Checkbutton(lock_row, text="🔒 Bloqueado", variable=lock_var,
                      bg=c["bg2"], fg=c["fg2"], selectcolor=c["bg3"],
                      activebackground=c["bg2"], relief=tk.FLAT, font=("Segoe UI",8),
                      command=lambda: widget_data.update({"locked": lock_var.get()}) or self._redraw()
                      ).pack(anchor="w", padx=8)

        tk.Button(self._prop_frame_inner, text="🗑 Deletar",
                 bg="#3a1010", fg=c["red"],
                 font=("Segoe UI",9), relief=tk.FLAT, pady=5,
                 cursor="hand2",
                 command=lambda: self._delete_widget(widget_data)
                 ).pack(fill=tk.X, pady=(12,0))

    def _apply_props(self, wd):
        if getattr(self, '_dragging', False):
            return
        try:
            wd["id"]   = self._prop_vars["id"].get()
            wd["x"]    = int(self._prop_vars["x"].get() or 0)
            wd["y"]    = int(self._prop_vars["y"].get() or 0)
            # width — aceita número, match_parent ou wrap_content
            wv = self._prop_vars["w"].get()
            if wv in ("match_parent", "wrap_content"):
                wd["w"] = wv
            else:
                wd["w"] = int(wv or 80)
            hv = self._prop_vars["h"].get()
            if hv in ("match_parent", "wrap_content"):
                wd["h"] = hv
            else:
                wd["h"] = int(hv or 40)
            wd["bg"]   = self._prop_vars["bg"].get()
            wd["fg"]   = self._prop_vars["fg"].get()
            wd["size"] = self._prop_vars["size"].get()
            if "text" in self._prop_vars:
                wd["text"] = self._prop_vars["text"].get()
            self._redraw()
        except ValueError:
            pass

    HANDLE_SIZE = 6
    HANDLES = [
        (0,   0,   -1, -1),   # top-left
        (0.5, 0,    0, -1),   # top-center
        (1,   0,    1, -1),   # top-right
        (1,   0.5,  1,  0),   # mid-right
        (1,   1,    1,  1),   # bottom-right
        (0.5, 1,    0,  1),   # bottom-center
        (0,   1,   -1,  1),   # bottom-left
        (0,   0.5, -1,  0),   # mid-left
    ]

    def _canvas_bindings(self):
        cv = self.canvas
        cv.bind("<ButtonPress-1>",   self._on_press)
        cv.bind("<ButtonRelease-1>", self._on_release)
        cv.bind("<Double-Button-1>", self._on_dbl)
        cv.bind("<Motion>",          self._on_motion)
        root = cv.winfo_toplevel()
        root.bind("<B1-Motion>",       self._on_drag_all, add="+")
        root.bind("<ButtonRelease-1>", self._on_release,  add="+")
        # undo/redo
        root.bind("<Control-z>", self._undo, add="+")
        root.bind("<Control-y>", self._redo, add="+")
        root.bind("<Control-Z>", self._redo, add="+")
        # copy/paste/duplicate
        root.bind("<Control-c>", self._copy_widget,    add="+")
        root.bind("<Control-v>", self._paste_widget,   add="+")
        root.bind("<Control-d>", self._duplicate,      add="+")
        # delete
        root.bind("<Delete>",    self._delete_selected, add="+")
        root.bind("<BackSpace>", self._delete_selected, add="+")
        # zoom
        cv.bind("<Control-MouseWheel>", self._on_zoom)
        cv.bind("<Control-Button-4>",   lambda e: self._on_zoom_delta(1))
        cv.bind("<Control-Button-5>",   lambda e: self._on_zoom_delta(-1))
        root.bind("<Control-0>",        self._zoom_reset, add="+")
        # grid visual
        root.bind("<Control-g>",        self._toggle_grid, add="+")
        # tema preview
        root.bind("<Control-t>",        self._toggle_theme, add="+")
        # lock widget
        root.bind("<Control-l>",        self._toggle_lock, add="+")
        # agrupar seleção
        root.bind("<Control-Shift-G>",  self._group_selected, add="+")
        root.bind("<Control-G>",        self._group_selected, add="+")

    def _toggle_snap(self, event=None):
        self.snap_grid = 0 if self.snap_grid else 8
        if self.ide:
            self.ide.log(f"Snap: {'8px' if self.snap_grid else 'desligado'}", "accent")

    def _delete_selected(self, event=None):
        if self.selected:
            self._delete_widget(self.selected)


    def _handle_at(self, wd, mx, my):
        hs = self.HANDLE_SIZE
        rw = self._resolve_dim(wd, "w")
        rh = self._resolve_dim(wd, "h")
        for i,(fx,fy,rx,ry) in enumerate(self.HANDLES):
            hx = wd["x"] + int(rw*fx)
            hy = wd["y"] + int(rh*fy)
            if abs(mx-hx) <= hs and abs(my-hy) <= hs:
                return i
        return None

    _CURSOR_MAP = [
        ("top_left_corner",    "size_nw_se"),
        ("top_side",           "size_ns"),
        ("top_right_corner",   "size_ne_sw"),
        ("right_side",         "size_we"),
        ("bottom_right_corner","size_nw_se"),
        ("bottom_side",        "size_ns"),
        ("bottom_left_corner", "size_ne_sw"),
        ("left_side",          "size_we"),
    ]

    def _set_cursor(self, candidates):
        for c in (candidates if isinstance(candidates, list) else [candidates]):
            try:
                self.canvas.config(cursor=c)
                return
            except Exception:
                pass
        self.canvas.config(cursor="")

    def _on_motion(self, event):
        cv = self.canvas
        mx = int(cv.canvasx(event.x))
        my = int(cv.canvasy(event.y))
        if self.selected:
            hi = self._handle_at(self.selected, mx, my)
            if hi is not None:
                x11, win = self._CURSOR_MAP[hi]
                self._set_cursor([x11, win, "fleur"])
                return
            wd = self.selected
            rw = self._resolve_dim(wd, "w")
            rh = self._resolve_dim(wd, "h")
            if wd["x"] <= mx <= wd["x"]+rw and wd["y"] <= my <= wd["y"]+rh:
                self._set_cursor(["fleur", "move"])
                return
        self._set_cursor("")

    def _on_press(self, event):
        cv  = self.canvas
        mx  = int(cv.canvasx(event.x))
        my  = int(cv.canvasy(event.y))
        # guarda posição absoluta da tela para delta no drag
        self._last_root_x = event.x_root
        self._last_root_y = event.y_root

        if self.selected:
            hi = self._handle_at(self.selected, mx, my)
            if hi is not None:
                wd = self.selected
                self._pmx      = mx
                self._pmy      = my
                self._pwx      = wd["x"]
                self._pwy      = wd["y"]
                self._pww      = wd["w"]
                self._pwh      = wd["h"]

                # resistência de 500ms se w ou h for MP/WC
                is_dynamic = (wd["w"] in ("match_parent","wrap_content") or
                              wd["h"] in ("match_parent","wrap_content"))
                if is_dynamic:
                    self._action = None  # bloqueia resize por enquanto
                    self._resist_handle = hi
                    self._resist_timer  = self.canvas.after(500, self._unlock_resize)
                else:
                    self._action = ("resize", hi)
                return

        hit = self._hit_test(mx, my)
        if hit:
            # lock — ignora clique
            if hit.get("locked"):
                return
            self._push_history()
            shift = bool(event.state & 0x1)  # Shift pressionado
            if shift:
                # multi-seleção
                if hit in self.selected_many:
                    self.selected_many.remove(hit)
                else:
                    self.selected_many.append(hit)
                self.selected = hit
            else:
                if hit not in self.selected_many:
                    self.selected_many = [hit]
                self.selected = hit
            self._action   = ("move",)
            self._pmx      = mx
            self._pmy      = my
            self._pwx      = hit["x"]
            self._pwy      = hit["y"]
            self._pww      = self._resolve_dim(hit, "w")
            self._pwh      = self._resolve_dim(hit, "h")
            self._offx     = mx - hit["x"]
            self._offy     = my - hit["y"]
            # guarda origens de todos selecionados para mover junto
            self._multi_drag_origins = {
                id(w): (w["x"], w["y"]) for w in self.selected_many
            }
            self._show_props(hit)
        else:
            if not (event.state & 0x1):  # sem Shift limpa seleção
                self.selected_many = []
                self.selected  = None
                self._action   = None
                self._show_no_selection()
        self._redraw()

    def _on_drag_all(self, event):
        if not self.selected or not self._action:
            return

        self._dragging = True
        cv = self.canvas
        wd = self.selected
        # delta incremental — funciona mesmo fora do canvas
        dx = event.x_root - self._last_root_x
        dy = event.y_root - self._last_root_y
        self._last_root_x = event.x_root
        self._last_root_y = event.y_root
        mx = int(cv.canvasx(event.x))
        my = int(cv.canvasy(event.y))
        MIN_W, MIN_H = 20, 16

        if self._action[0] == "move":
            new_x = max(0, wd["x"] + dx)
            new_y = max(0, wd["y"] + dy)

            # ── guidelines de alinhamento ──────────────────────────
            cw = cv.winfo_width()
            ch = cv.winfo_height()
            rw = self._resolve_dim(wd, "w")
            rh = self._resolve_dim(wd, "h")
            SHOW  = 10   # px para mostrar guideline
            SNAP  = 2    # px para grudar
            MARGIN = 16

            self._guidelines = []

            def try_x(val, gx):
                nonlocal new_x
                if abs(new_x - val) < SHOW:
                    self._guidelines.append(("v", gx))
                if abs(new_x - val) < SNAP:
                    new_x = val

            def try_y(val, gy):
                nonlocal new_y
                if abs(new_y - val) < SHOW:
                    self._guidelines.append(("h", gy))
                if abs(new_y - val) < SNAP:
                    new_y = val

            try_x(MARGIN, MARGIN)
            try_x(cw - rw - MARGIN, cw - MARGIN)
            try_x((cw - rw) // 2, cw // 2)
            try_y(MARGIN, MARGIN)
            try_y(ch - rh - MARGIN, ch - MARGIN)
            try_y((ch - rh) // 2, ch // 2)

            for other in self._all_widgets():
                if other is wd:
                    continue
                ox2 = other["x"]
                oy2 = other["y"]
                ow2 = self._resolve_dim(other, "w")
                oh2 = self._resolve_dim(other, "h")
                try_x(ox2, ox2)
                try_x(ox2 + ow2, ox2 + ow2)
                try_x(ox2 + (ow2 - rw)//2, ox2 + ow2//2)
                try_y(oy2, oy2)
                try_y(oy2 + oh2, oy2 + oh2)
                try_y(oy2 + (oh2 - rh)//2, oy2 + oh2//2)

            wd["x"] = new_x
            wd["y"] = new_y
            # move todos os outros selecionados com o mesmo delta
            total_dx = new_x - (self._multi_drag_origins.get(id(wd), (new_x,0))[0])
            total_dy = new_y - (self._multi_drag_origins.get(id(wd), (0,new_y))[1])
            for other in self.selected_many:
                if other is wd:
                    continue
                if other.get("locked"):
                    continue
                ox0, oy0 = self._multi_drag_origins.get(id(other), (other["x"], other["y"]))
                other["x"] = max(0, ox0 + total_dx)
                other["y"] = max(0, oy0 + total_dy)
            if hasattr(self, '_prop_vars') and self._prop_vars:
                if "x" in self._prop_vars:
                    self._prop_vars["x"].set(str(wd["x"]))
                if "y" in self._prop_vars:
                    self._prop_vars["y"].set(str(wd["y"]))

        elif self._action[0] == "resize":
            _, _, rx, ry = self.HANDLES[self._action[1]]
            dx = mx - self._pmx
            dy = my - self._pmy

            if rx == -1:
                nw = max(MIN_W, self._snap(self._pww - dx))
                wd["x"] = max(0, self._pwx + self._pww - nw)
                wd["w"] = nw
            elif rx == 1:
                wd["w"] = max(MIN_W, self._snap(self._pww + dx))

            if ry == -1:
                nh = max(MIN_H, self._snap(self._pwh - dy))
                wd["y"] = max(0, self._pwy + self._pwh - nh)
                wd["h"] = nh
            elif ry == 1:
                wd["h"] = max(MIN_H, self._snap(self._pwh + dy))

        self._sync_props(wd)
        self._redraw()

    def _sync_props(self, wd):
        for k in ("x","y","w","h"):
            if k in self._prop_vars:
                self._prop_vars[k].set(str(wd[k]))

    def _unlock_resize(self):
        """Chamado após 500ms — converte MP/WC para px e libera resize."""
        if not self.selected:
            return
        wd = self.selected
        _, _, rx, ry = self.HANDLES[self._resist_handle]
        # converte para número antes de redimensionar
        if isinstance(wd["w"], str):
            wd["w"] = self.canvas.winfo_width() // 2
        if isinstance(wd["h"], str):
            wd["h"] = self.canvas.winfo_height() // 2
        self._pww = wd["w"]
        self._pwh = wd["h"]
        self._action = ("resize", self._resist_handle)
        self._show_props(wd)
        self._redraw()

    def _on_release(self, event):
        if hasattr(self, '_resist_timer') and self._resist_timer:
            self.canvas.after_cancel(self._resist_timer)
            self._resist_timer = None
        self._dragging = False
        self._action = None
        self._guidelines = []
        self._redraw()

    def _push_history(self):
        """Salva snapshot do estado atual para undo."""
        import copy
        self._history.append(copy.deepcopy(self.widgets))
        self._future.clear()
        if len(self._history) > 50:
            self._history.pop(0)

    def _undo(self, event=None):
        if not self._history:
            return
        import copy
        self._future.append(copy.deepcopy(self.widgets))
        self.widgets = self._history.pop()
        self.selected = None
        self._show_no_selection()
        self._redraw()
        self._refresh_tree()

    def _redo(self, event=None):
        if not self._future:
            return
        import copy
        self._history.append(copy.deepcopy(self.widgets))
        self.widgets = self._future.pop()
        self.selected = None
        self._show_no_selection()
        self._redraw()
        self._refresh_tree()

    def _copy_widget(self, event=None):
        if not self.selected:
            return
        import copy
        self._clipboard = copy.deepcopy(self.selected)

    def _paste_widget(self, event=None):
        if not self._clipboard:
            return
        import copy
        new_wd = copy.deepcopy(self._clipboard)
        new_wd["id"] = new_wd["type"].lower() + str(len(self._all_widgets())+1)
        new_wd["x"] += 16
        new_wd["y"] += 16
        self._push_history()
        self.widgets.append(new_wd)
        self.selected = new_wd
        self._show_props(new_wd)
        self._redraw()
        self._refresh_tree()

    def _snap(self, v):
        """Snap suave — só gruda quando está muito perto de uma linha de grid."""
        if self.snap_grid <= 0:
            return v
        nearest = round(v / self.snap_grid) * self.snap_grid
        # só gruda se estiver a menos de 2px da linha
        if abs(v - nearest) <= 2:
            return nearest
        return v


    def _on_dbl(self, event):
        cv = self.canvas
        mx = int(cv.canvasx(event.x))
        my = int(cv.canvasy(event.y))
        hit = self._hit_test(mx, my)
        if hit and hit.get("text") is not None:
            self._inline_edit(hit)

    def _resolve_dim(self, wd, key, parent=None):
        """Resolve match_parent/wrap_content para número."""
        v = wd.get(key, 80 if key=="w" else 40)
        if v == "match_parent":
            if parent:
                return parent.get(key, 200)
            return 200
        if v == "wrap_content":
            return 160 if key=="w" else 40
        try:
            return int(v)
        except:
            return 80

    def _hit_test(self, x, y):
        """Busca o widget mais específico (filho antes do pai)."""
        def search(lst, ox=0, oy=0, parent=None):
            for wd in reversed(lst):
                ax = wd["x"] + ox
                ay = wd["y"] + oy
                rw = self._resolve_dim(wd, "w", parent)
                rh = self._resolve_dim(wd, "h", parent)
                child_hit = search(wd.get("children", []), ox=ax, oy=ay, parent=wd)
                if child_hit:
                    return child_hit
                if ax <= x <= ax+rw and ay <= y <= ay+rh:
                    return wd
            return None
        return search(self.widgets)

    def _add_widget(self, wtype, color):
        offset = len(self.widgets) * 20 % 100
        defaults = {
            "type": wtype, "color": color,
            "id": f"{wtype.lower()}{len(self.widgets)+1}",
            "x": 20+offset, "y": 20+offset,
            "w": 160, "h": 40,
            "text": wtype,
            "bg": "#2d2d30", "fg": "#d4d4d4", "size": "14",
        }
        if wtype == "View":
            defaults.update({"w":120,"h":80,"text":""})
        elif wtype == "ImageView":
            defaults.update({"w":80,"h":80,"text":"[img]"})
        elif wtype in ("CheckBox","RadioButton","Switch"):
            defaults.update({"w":140,"h":30})
        elif wtype == "ProgressBar":
            defaults.update({"w":200,"h":20,"text":""})
        elif wtype == "SeekBar":
            defaults.update({"w":180,"h":32})
        elif wtype == "Spinner":
            defaults.update({"w":160,"h":36,"text":""})
        elif wtype == "ListView":
            defaults.update({"w":200,"h":160,"text":""})
        elif wtype == "GridView":
            defaults.update({"w":200,"h":180,"text":""})

        # containers têm lista de filhos
        CONTAINERS = {"LinearLayout","FrameLayout","ScrollView",
                      "HorizontalScrollView","CardView","ListView","GridView"}
        if wtype in CONTAINERS:
            defaults["children"] = []

        # se há um container selecionado, adiciona como filho dele
        if (self.selected and
                self.selected.get("type") in CONTAINERS and
                wtype not in CONTAINERS):
            # posição relativa ao container — começa no canto superior esquerdo
            defaults["x"] = 8
            defaults["y"] = 8 + len(self.selected.get("children",[])) * 44
            defaults["w"] = min(defaults["w"], self.selected["w"] - 16)
            defaults["parent"] = id(self.selected)
            self.selected["children"].append(defaults)
        else:
            defaults["parent"] = None
            self.widgets.append(defaults)

        self._push_history()
        self.selected = defaults
        self._anchor_wd = {"x": defaults["x"], "y": defaults["y"],
                           "w": defaults["w"], "h": defaults["h"]}
        self._show_props(defaults)
        self._redraw()
        self._refresh_tree()

    def _delete_widget(self, wd):
        self._push_history()
        if wd in self.widgets:
            self.widgets.remove(wd)
        else:
            for w in self._all_widgets():
                if wd in w.get("children", []):
                    w["children"].remove(wd)
                    break
        self.selected = None
        self._show_no_selection()
        self._redraw()
        self._refresh_tree()

    def _all_widgets(self, lst=None):
        """Itera todos os widgets recursivamente."""
        if lst is None:
            lst = self.widgets
        result = []
        for w in lst:
            result.append(w)
            result.extend(self._all_widgets(w.get("children", [])))
        return result

    def _redraw(self):
        cv = self.canvas
        cv.delete("all")

        cw = max(int(cv.cget("width")), cv.winfo_width())
        ch = max(int(cv.cget("height")), cv.winfo_height())

        # tema de preview
        bg_canvas = "#1e1e1e" if self.preview_theme == "dark" else "#ffffff"
        cv.create_rectangle(0, 0, cw, ch, fill=bg_canvas, outline="")

        # grid visual
        if self.show_grid:
            gs = max(16, self.snap_grid * 2)
            for gx in range(0, cw, gs):
                cv.create_line(gx, 0, gx, ch, fill="#e8e8e8" if self.preview_theme=="light" else "#333333", width=1)
            for gy in range(0, ch, gs):
                cv.create_line(0, gy, cw, gy, fill="#e8e8e8" if self.preview_theme=="light" else "#333333", width=1)

        # régua
        if self.show_ruler:
            RS = self.RULER_SIZE
            cv.create_rectangle(0, 0, cw, RS, fill="#2a2a2e", outline="")
            cv.create_rectangle(0, 0, RS, ch, fill="#2a2a2e", outline="")
            for rx in range(0, cw, 50):
                cv.create_line(rx, RS-4, rx, RS, fill="#666666", width=1)
                if rx > 0:
                    cv.create_text(rx, RS//2, text=str(rx), fill="#888888",
                                   font=("Segoe UI",6))
            for ry in range(0, ch, 50):
                cv.create_line(RS-4, ry, RS, ry, fill="#666666", width=1)
                if ry > 0:
                    cv.create_text(RS//2, ry, text=str(ry), fill="#888888",
                                   font=("Segoe UI",6))

        def draw_widget(wd, ox=0, oy=0, parent=None):
            # resolve match_parent e wrap_content
            raw_w = wd["w"]
            raw_h = wd["h"]
            pw = parent["w"] if parent else self.canvas.winfo_width()
            ph = parent["h"] if parent else self.canvas.winfo_height()
            rw = pw if raw_w == "match_parent" else (160 if raw_w == "wrap_content" else raw_w)
            rh = ph if raw_h == "match_parent" else (40  if raw_h == "wrap_content" else raw_h)

            # ox,oy = offset do pai (posição absoluta do pai na tela)
            x = wd["x"] + ox
            y = wd["y"] + oy
            w, h = rw, rh
            is_sel  = (wd is self.selected)
            acc     = wd["color"]
            bg_col  = wd.get("bg","#f0f0f0")
            fg_col  = wd.get("fg","#222222")
            text    = wd.get("text","")
            try: size = min(int(wd.get("size","13")), 14)
            except: size = 13
            t = wd["type"]
            fn = ("Segoe UI", size)
            fb = ("Segoe UI", size, "bold")

            def rect(x1,y1,x2,y2,fill="",outline="",width=0,dash=None):
                kw = dict(fill=fill, outline=outline, width=width)
                if dash: kw["dash"] = dash
                cv.create_rectangle(x1,y1,x2,y2,**kw)

            if t == "View":
                rect(x,y,x+w,y+h, fill=bg_col if bg_col!="#2a2a2e" else "#e8e8e8")

            elif t == "ImageView":
                rect(x,y,x+w,y+h, fill="#eeeeee")
                cv.create_line(x+4,y+4,x+w-4,y+h-4, fill="#bbbbbb", width=1)
                cv.create_line(x+w-4,y+4,x+4,y+h-4, fill="#bbbbbb", width=1)
                rect(x+4,y+4,x+w-4,y+h-4, outline="#cccccc", width=1)

            elif t == "Button":
                col = acc if acc not in ("#858585","#2a2a2e") else "#007acc"
                rect(x,y,x+w,y+h, fill=col)
                cv.create_text(x+w//2, y+h//2, text=text or "Button",
                              fill="#ffffff", font=fb)

            elif t == "TextView":
                cv.create_text(x+4, y+h//2,
                              text=text or "TextView",
                              fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                              font=fn, anchor="w")

            elif t == "EditText":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                hint = text or "Digite aqui..."
                cv.create_text(x+8, y+h//2, text=hint,
                              fill="#aaaaaa", font=fn, anchor="w")

            elif t == "ProgressBar":
                ty = y+h//2-3
                rect(x,ty,x+w,ty+6, fill="#e0e0e0")
                rect(x,ty,x+w//2,ty+6, fill=acc)

            elif t == "SeekBar":
                ty = y+h//2-2
                rect(x,ty,x+w,ty+4, fill="#e0e0e0")
                rect(x,ty,x+w*6//10,ty+4, fill=acc)
                tx = x+w*6//10
                cv.create_oval(tx-7,y+h//2-7,tx+7,y+h//2+7, fill=acc, outline="")

            elif t == "Switch":
                sw=44; sh=22; sy=y+(h-sh)//2
                rect(x,sy,x+sw,sy+sh, fill="#dddddd")
                cv.create_oval(x+sw-sh+2,sy+2,x+sw-2,sy+sh-2, fill=acc, outline="")
                cv.create_text(x+sw+8,y+h//2, text=text or "Switch",
                              fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                              font=fn, anchor="w")

            elif t == "CheckBox":
                bsz=min(h-4,18); by=y+(h-bsz)//2
                rect(x+2,by,x+2+bsz,by+bsz, fill=acc)
                cv.create_line(x+5,by+bsz//2,x+2+bsz//2,by+bsz-3, fill="#fff",width=2)
                cv.create_line(x+2+bsz//2,by+bsz-3,x+bsz,by+3, fill="#fff",width=2)
                cv.create_text(x+bsz+10,y+h//2,
                              text=text or "CheckBox",
                              fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                              font=fn, anchor="w")

            elif t == "RadioButton":
                bsz=min(h-4,18); by=y+(h-bsz)//2
                cv.create_oval(x+2,by,x+2+bsz,by+bsz, fill="#ffffff", outline=acc, width=2)
                cv.create_oval(x+6,by+4,x+bsz-2,by+bsz-4, fill=acc, outline="")
                cv.create_text(x+bsz+10,y+h//2,
                              text=text or "RadioButton",
                              fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                              font=fn, anchor="w")

            elif t == "Spinner":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                cv.create_text(x+8,y+h//2,
                              text=text or "Selecionar",
                              fill=fg_col if fg_col!="#e0e0e0" else "#444444",
                              font=fn, anchor="w")
                cx2=x+w-12; cy2=y+h//2
                cv.create_polygon(cx2-5,cy2-3,cx2+5,cy2-3,cx2,cy2+4, fill="#888888")

            elif t == "ListView":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#e0e0e0", width=1)
                cv.create_text(x+4,y+10, text="ListView",
                               fill="#aaaaaa", font=("Segoe UI",7), anchor="w")
                if not wd.get("children"):
                    # placeholder visual quando vazio
                    rh = max(22, (h-18)//4)
                    for i in range(min(5, (h-18)//rh)):
                        ry2 = y+18+i*rh
                        if ry2+rh > y+h: break
                        if i > 0:
                            cv.create_line(x,ry2,x+w,ry2, fill="#eeeeee", width=1)
                        rect(x+8,ry2+rh//2-4,x+w-8,ry2+rh//2+4, fill="#e8e8e8")

            elif t == "GridView":
                cols = int(wd.get("numColumns", 2))
                gap = 4
                cw2 = (w - gap*(cols+1)) // cols
                ch2 = cw2
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#e0e0e0", width=1)
                cv.create_text(x+4,y+10, text="GridView",
                               fill="#aaaaaa", font=("Segoe UI",7), anchor="w")
                if not wd.get("children"):
                    # placeholder visual quando vazio
                    for i in range(min(6, cols * max(1,(h-18)//(ch2+gap)))):
                        ci=i%cols; ri=i//cols
                        cx2=x+gap+(cw2+gap)*ci; cy2=y+18+gap+(ch2+gap)*ri
                        if cy2+ch2>y+h: break
                        rect(cx2,cy2,cx2+cw2,cy2+ch2, fill="#e8e8e8", outline="#dddddd", width=1)

            elif t == "ImageButton":
                col = acc if acc not in ("#858585","#2a2a2e") else "#5a5a7a"
                rect(x,y,x+w,y+h, fill=col)
                ic_x, ic_y = x+w//2, y+h//2
                ic_s = max(8, min(w,h)//4)
                rect(ic_x-ic_s,ic_y-ic_s,ic_x+ic_s,ic_y+ic_s, outline="#ffffff88", width=1)
                cv.create_oval(ic_x-ic_s//2,ic_y-ic_s,ic_x,ic_y-ic_s//3, fill="#ffffff88", outline="")
                cv.create_polygon(ic_x-ic_s,ic_y+ic_s, ic_x-ic_s//3,ic_y,
                                  ic_x+ic_s//2,ic_y+ic_s//2, ic_x+ic_s,ic_y-ic_s//4,
                                  ic_x+ic_s,ic_y+ic_s, fill="#ffffff55", outline="")

            elif t == "FloatingActionButton":
                r2=min(w,h)//2
                cx2=x+w//2; cy2=y+h//2
                col = acc if acc not in ("#858585","#2a2a2e") else "#007acc"
                cv.create_oval(cx2-r2,cy2-r2,cx2+r2,cy2+r2, fill=col, outline="")
                lbl2 = text or "+"
                cv.create_text(cx2,cy2, text=lbl2, fill="#ffffff",
                               font=("Segoe UI",max(10,r2//2),"bold"))

            elif t == "ToggleButton":
                col = acc if acc not in ("#858585","#2a2a2e") else "#4a7a4a"
                rect(x,y,x+w,y+h, fill=col, outline="#666666", width=1)
                cv.create_text(x+w//2,y+h//2, text=text or "ON",
                               fill="#ffffff", font=fb)

            elif t == "AutoCompleteTextView":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#4ec9b0", width=1)
                cv.create_text(x+8,y+h//2, text=text or "Type to search...",
                               fill="#aaaaaa", font=fn, anchor="w")
                cv.create_polygon(x+w-12,y+h//2-3,x+w-4,y+h//2-3,
                                  x+w-8,y+h//2+3, fill="#888888")
                if h > 30:
                    rect(x,y+h,x+w,y+h+20, fill="#ffffff", outline="#cccccc", width=1)
                    cv.create_text(x+8,y+h+10, text="suggestion...",
                                   fill="#aaaaaa", font=("Segoe UI",8), anchor="w")

            elif t == "SearchView":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                cv.create_text(x+8,y+h//2, text="⌕", fill="#888888",
                               font=("Segoe UI",13), anchor="w")
                cv.create_text(x+26,y+h//2, text=text or "Search...",
                               fill="#aaaaaa", font=fn, anchor="w")

            elif t == "TextClock":
                import time as _time
                now = _time.strftime("%H:%M")
                cv.create_text(x+w//2,y+h//2, text=text or now,
                               fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                               font=("Segoe UI",max(10,h//2),"bold"))

            elif t == "RatingBar":
                star_x = x+4
                for i in range(5):
                    col2 = "#f5a623" if i < 3 else "#dddddd"
                    cv.create_text(star_x+i*((w-8)//5)+6, y+h//2,
                                   text="★", fill=col2,
                                   font=("Segoe UI", max(8,h//2-2)))

            elif t == "NumberPicker":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                bw=32
                rect(x,y,x+bw,y+h, fill="#e8e8e8", outline="#cccccc", width=1)
                cv.create_text(x+bw//2,y+h//2, text="−", fill="#444",
                               font=("Segoe UI",14,"bold"))
                cv.create_text(x+w//2,y+h//2, text="50",
                               fill=fg_col if fg_col!="#e0e0e0" else "#222222",
                               font=("Segoe UI",max(10,h//2-2),"bold"))
                rect(x+w-bw,y,x+w,y+h, fill="#e8e8e8", outline="#cccccc", width=1)
                cv.create_text(x+w-bw//2,y+h//2, text="+", fill="#444",
                               font=("Segoe UI",14,"bold"))

            elif t == "TimePicker":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                cv.create_text(x+w//2,y+h//2, text="12:00",
                               fill="#222222", font=("Segoe UI",max(12,h//3),"bold"))

            elif t == "DatePicker":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#cccccc", width=1)
                rect(x,y,x+w,y+min(30,h//4), fill=acc if acc!="#2a2a2e" else "#007acc")
                cv.create_text(x+w//2,y+min(15,h//8),
                               text="March 2026", fill="#ffffff", font=fn)
                cv.create_text(x+w//2,y+h//2+4,
                               text="1  2  3  4  5  6  7",
                               fill="#444444", font=("Segoe UI",8))
                cv.create_text(x+w//2,y+h//2+16,
                               text="8  9 10 11 12 13 14",
                               fill="#444444", font=("Segoe UI",8))

            elif t == "ScrollView":
                rect(x,y,x+w,y+h, fill="#f8f8f8", outline="#e0e0e0",
                     width=1, dash=(4,3))
                cv.create_text(x+w//2,y+10, text="ScrollView",
                               fill="#aaaaaa", font=("Segoe UI",7))
                rect(x+w-6,y+4,x+w-2,y+h-4, fill="#dddddd")
                rect(x+w-6,y+4,x+w-2,y+h//3, fill="#aaaaaa")

            elif t == "HorizontalScrollView":
                rect(x,y,x+w,y+h, fill="#f8f8f8", outline="#e0e0e0",
                     width=1, dash=(4,3))
                cv.create_text(x+w//2,y+h//2, text="HScrollView",
                               fill="#aaaaaa", font=("Segoe UI",7))
                rect(x+4,y+h-6,x+w-4,y+h-2, fill="#dddddd")
                rect(x+4,y+h-6,x+w//3,y+h-2, fill="#aaaaaa")

            elif t == "LinearLayout":
                orient = wd.get("orientation", "vertical")
                rect(x,y,x+w,y+h, fill="#f8faff", outline="#007acc",
                     width=1, dash=(6,3))
                cv.create_text(x+4,y+10, text=f"LinearLayout ({orient})",
                               fill="#007acc", font=("Segoe UI",7), anchor="w")

            elif t == "FrameLayout":
                rect(x,y,x+w,y+h, fill="#f8fff8", outline="#6a9955",
                     width=1, dash=(6,3))
                cv.create_text(x+4,y+10, text="FrameLayout",
                               fill="#6a9955", font=("Segoe UI",7), anchor="w")

            elif t == "CardView":
                rect(x+3,y+3,x+w+3,y+h+3, fill="#cccccc")
                rect(x,y,x+w,y+h, fill="#ffffff", outline="#e0e0e0", width=1)
                cv.create_text(x+4,y+10, text="CardView",
                               fill="#aaaaaa", font=("Segoe UI",7), anchor="w")

            elif t == "Toolbar":
                col = acc if acc not in ("#858585","#2a2a2e") else "#1c2d63"
                rect(x,y,x+w,y+h, fill=col)
                cv.create_text(x+16,y+h//2, text=text or "Toolbar",
                               fill="#ffffff", font=("Segoe UI",11,"bold"), anchor="w")
                cv.create_text(x+w-12,y+h//2, text="⋮",
                               fill="#ffffff", font=("Segoe UI",14))

            elif t == "TabView":
                rect(x,y,x+w,y+h, fill="#f5f5f5", outline="#e0e0e0", width=1)
                tab_w = w//3
                labels = ["Tab 1","Tab 2","Tab 3"]
                for i,lbl in enumerate(labels):
                    tx2=x+i*tab_w
                    bg2="#ffffff" if i==0 else "#f5f5f5"
                    rect(tx2,y,tx2+tab_w,y+h, fill=bg2, outline="#e0e0e0", width=1)
                    cv.create_text(tx2+tab_w//2,y+h//2, text=lbl,
                                   fill="#222222" if i==0 else "#888888",
                                   font=fn)
                col = acc if acc!="#2a2a2e" else "#007acc"
                rect(x,y+h-3,x+tab_w,y+h, fill=col)

            elif t == "BottomNavigationBar":
                col = acc if acc not in ("#858585","#2a2a2e") else "#1c2d63"
                rect(x,y,x+w,y+h, fill=col)
                icons=["🏠","🔍","❤","👤"]
                iw=w//len(icons)
                for i,ic in enumerate(icons):
                    cv.create_text(x+i*iw+iw//2,y+h//2, text=ic,
                                   fill="#ffffff", font=("Segoe UI",12))

            elif t == "NavigationDrawer":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#e0e0e0", width=1)
                col = acc if acc!="#2a2a2e" else "#1c2d63"
                rect(x,y,x+w,y+min(60,h//4), fill=col)
                cv.create_text(x+w//2,y+min(30,h//8),
                               text=text or "Menu", fill="#ffffff", font=fn)
                items=["Home","Profile","Settings","Help"]
                ih=max(20,(h-min(60,h//4))//max(1,len(items)))
                for i,item in enumerate(items):
                    iy2=y+min(60,h//4)+i*ih
                    if iy2+ih>y+h: break
                    cv.create_line(x,iy2,x+w,iy2, fill="#eeeeee")
                    cv.create_text(x+12,iy2+ih//2, text=item,
                                   fill="#333333", font=fn, anchor="w")

            elif t == "ViewPager":
                rect(x,y,x+w,y+h, fill="#f0f0f0", outline="#e0e0e0", width=1)
                cv.create_text(x+w//2,y+h//2-10, text="Page 1 / 3",
                               fill="#888888", font=fn)
                dot_y=y+h-12
                for i in range(3):
                    col2 = acc if i==0 else "#dddddd"
                    cx2=x+w//2+(i-1)*14
                    cv.create_oval(cx2-5,dot_y-5,cx2+5,dot_y+5, fill=col2, outline="")

            elif t == "StatusBar":
                col = acc if acc not in ("#858585","#2a2a2e") else "#0f0f16"
                rect(x,y,x+w,y+h, fill=col)
                cv.create_text(x+w//2,y+h//2, text="12:00",
                               fill="#ffffff", font=("Segoe UI",9,"bold"))
                cv.create_text(x+w-30,y+h//2, text="80% ▲",
                               fill="#ffffff", font=("Segoe UI",8))

            elif t == "AlertDialog":
                rect(x+4,y+4,x+w+4,y+h+4, fill="#cccccc")  # sombra
                rect(x,y,x+w,y+h, fill="#ffffff", outline="#e0e0e0", width=1)
                cv.create_text(x+12,y+18, text=text or "Dialog Title",
                               fill="#222222", font=("Segoe UI",10,"bold"), anchor="w")
                cv.create_line(x,y+30,x+w,y+30, fill="#eeeeee")
                cv.create_text(x+12,y+h//2, text="Message content here",
                               fill="#666666", font=fn, anchor="w")
                col = acc if acc!="#2a2a2e" else "#007acc"
                btn_y=y+h-26
                rect(x+w-80,btn_y,x+w-8,btn_y+20, fill=col)
                cv.create_text(x+w-44,btn_y+10, text="OK",
                               fill="#ffffff", font=fn)

            elif t == "BottomSheet":
                rect(x,y,x+w,y+h, fill="#ffffff", outline="#e0e0e0", width=1)
                cx2=x+w//2
                rect(cx2-20,y+8,cx2+20,y+12, fill="#cccccc")
                cv.create_text(x+12,y+28, text=text or "Bottom Sheet",
                               fill="#222222", font=("Segoe UI",10,"bold"), anchor="w")
                for i in range(min(3,(h-40)//36)):
                    iy2=y+40+i*36
                    cv.create_line(x,iy2,x+w,iy2, fill="#eeeeee")
                    cv.create_text(x+16,iy2+18, text=f"Option {i+1}",
                                   fill="#444444", font=fn, anchor="w")

            elif t == "PopupMenu":
                rect(x+3,y+3,x+w+3,y+h+3, fill="#cccccc")
                rect(x,y,x+w,y+h, fill="#ffffff", outline="#e0e0e0", width=1)
                items=["Option 1","Option 2","Option 3"]
                ih2=h//max(1,len(items))
                for i,item in enumerate(items):
                    iy2=y+i*ih2
                    if i>0: cv.create_line(x,iy2,x+w,iy2, fill="#eeeeee")
                    cv.create_text(x+12,iy2+ih2//2, text=item,
                                   fill="#333333", font=fn, anchor="w")

            elif t == "Tooltip":
                rect(x,y,x+w,y+h, fill="#333333")
                cv.create_text(x+w//2,y+h//2, text=text or "Tooltip",
                               fill="#ffffff", font=fn)
                cx2=x+w//2; cy2=y+h
                cv.create_polygon(cx2-5,cy2,cx2+5,cy2,cx2,cy2+6, fill="#333333")

            elif t == "Snackbar":
                col = acc if acc not in ("#858585","#2a2a2e") else "#323232"
                rect(x,y,x+w,y+h, fill=col)
                cv.create_text(x+12,y+h//2, text=text or "Snackbar message",
                               fill="#ffffff", font=fn, anchor="w")
                cv.create_text(x+w-20,y+h//2, text="OK",
                               fill="#4ec9b0", font=("Segoe UI",9,"bold"))

            elif t == "Divider":
                rect(x,y+h//2-1,x+w,y+h//2+1, fill="#e0e0e0")

            elif t == "Space":
                rect(x,y,x+w,y+h, fill="", outline="#cccccc",
                     width=1, dash=(4,4))
                cv.create_text(x+w//2,y+h//2, text="space",
                               fill="#cccccc", font=("Segoe UI",8))

            elif t == "Badge":
                r2=min(w,h)//2
                cx2=x+w//2; cy2=y+h//2
                col = acc if acc not in ("#858585","#2a2a2e") else "#e53935"
                cv.create_oval(cx2-r2,cy2-r2,cx2+r2,cy2+r2, fill=col, outline="")
                cv.create_text(cx2,cy2, text=text or "3",
                               fill="#ffffff", font=("Segoe UI",max(8,r2-2),"bold"))

            elif t == "Chip":
                rect(x,y,x+w,y+h, fill="#e8eaf6", outline="#9fa8da", width=1)
                cv.create_text(x+w//2,y+h//2, text=text or "Chip",
                               fill="#3f51b5", font=fn)

            elif t == "CircleView":
                r2=min(w,h)//2; cx2=x+w//2; cy2=y+h//2
                col = acc if acc not in ("#858585","#2a2a2e") else "#5064c8"
                cv.create_oval(cx2-r2,cy2-r2,cx2+r2,cy2+r2, fill=col, outline="")
                if text:
                    cv.create_text(cx2,cy2, text=text,
                                   fill="#ffffff", font=fn)

            elif t == "Accordion":
                rect(x,y,x+w,y+h, fill="#fafafa", outline="#e0e0e0", width=1)
                sec_h=h//3
                labels=["Section 1 ▼","Section 2 ▶","Section 3 ▶"]
                for i,lbl in enumerate(labels):
                    sy2=y+i*sec_h
                    bg2="#f0f0f0" if i==0 else "#fafafa"
                    rect(x,sy2,x+w,sy2+sec_h, fill=bg2,
                         outline="#e0e0e0", width=1)
                    cv.create_text(x+10,sy2+sec_h//2, text=lbl,
                                   fill="#333333", font=fn, anchor="w")

            # ── filhos do container ────────────────────────────────────
            for child in wd.get("children", []):
                draw_widget(child, ox=x, oy=y, parent=wd)

            # lock icon
            if wd.get("locked"):
                cv.create_text(x+w-8, y+8, text="🔒",
                               font=("Segoe UI",8))

            # multi-select highlight
            if wd in self.selected_many and wd is not self.selected:
                rect(x-1,y-1,x+w+1,y+h+1, outline="#f29900", width=1)

            if is_sel:
                rect(x-1,y-1,x+w+1,y+h+1, outline="#1a73e8", width=1)
                hs = VisualEditor.HANDLE_SIZE
                for fx,fy,_rx,_ry in VisualEditor.HANDLES:
                    hx = x + int(w*fx)
                    hy = y + int(h*fy)
                    cv.create_rectangle(
                        hx-hs, hy-hs, hx+hs, hy+hs,
                        fill="#ffffff", outline="#1a73e8", width=1
                    )

        for wd in self.widgets:
            draw_widget(wd)

        # ── minimap ────────────────────────────────────────────────
        mm = self._minimap_canvas
        if mm:
            mm.delete("all")
            mw = mm.winfo_width() or 180
            mh = mm.winfo_height() or 80
            sx = mw / max(cw, 1)
            sy = mh / max(ch, 1)
            mm.create_rectangle(0,0,mw,mh, fill="#1a1a1a")
            def draw_mini(widgets_list):
                for w in widgets_list:
                    mx2 = int(w["x"] * sx)
                    my2 = int(w["y"] * sy)
                    mw2 = max(2, int(self._resolve_dim(w,"w") * sx))
                    mh2 = max(2, int(self._resolve_dim(w,"h") * sy))
                    col = w.get("color","#4ec9b0")
                    mm.create_rectangle(mx2,my2,mx2+mw2,my2+mh2,
                                        fill=col, outline="")
                    draw_mini(w.get("children",[]))
            draw_mini(self.widgets)
            # viewport indicator
            mm.create_rectangle(0,0,mw,mh, outline="#007acc", width=1)

        # ── guidelines de alinhamento ──────────────────────────────
        for gl in getattr(self, '_guidelines', []):
            direction, pos = gl
            if direction == "v":
                cv.create_line(pos, 0, pos, ch,
                               fill="#1a73e8", width=1, dash=(2,4))
            else:
                cv.create_line(0, pos, cw, pos,
                               fill="#1a73e8", width=1, dash=(2,4))

        # scrollregion removida — canvas sem scroll para drag funcionar

    def _inline_edit(self, wd):
        c = self.c
        cv = self.canvas
        x,y,w,h = wd["x"],wd["y"],wd["w"],wd["h"]
        var = tk.StringVar(value=wd.get("text",""))
        entry = tk.Entry(cv, textvariable=var, bg=c["bg3"], fg=c["fg"],
                        font=("Segoe UI",11), relief=tk.FLAT,
                        insertbackground=c["cursor"], bd=0)
        entry_win = cv.create_window(x+2, y+2, window=entry,
                                      width=w-4, height=h-4, anchor="nw")
        def confirm(e=None):
            wd["text"] = var.get()
            if "text" in self._prop_vars:
                self._prop_vars["text"].set(var.get())
            cv.delete(entry_win)
            entry.destroy()
            self._redraw()
        entry.bind("<Return>", confirm)
        entry.bind("<Escape>", confirm)
        entry.bind("<FocusOut>", confirm)
        entry.focus_set()
        entry.select_range(0, tk.END)

    # ── DPI do canvas (simula a tela alvo) ────────────────────────────────
    CANVAS_DPI = 160  # baseline — 1px = 1dp
    # Para simular Root Zero (540x960 ~196dpi), mude para 196

    def _px_to_dp(self, px):
        """Converte pixels do canvas para dp (para salvar no XML)."""
        if isinstance(px, str):
            return px  # match_parent / wrap_content
        return round(px * 160 / max(self.CANVAS_DPI, 1))

    def _dp_to_px(self, dp):
        """Converte dp do XML para pixels do canvas."""
        if isinstance(dp, str):
            if dp == "match_parent": return -1
            if dp == "wrap_content": return -2
            if dp.endswith("dp"):
                return round(float(dp[:-2]) * self.CANVAS_DPI / 160)
            if dp.endswith("sp"):
                return round(float(dp[:-2]) * self.CANVAS_DPI / 160)
            if dp.endswith("px"):
                return int(float(dp[:-2]))
            try: return round(float(dp) * self.CANVAS_DPI / 160)
            except: return 0
        return round(dp * self.CANVAS_DPI / 160)

    def save_layout(self, path):
        os.makedirs(os.path.dirname(path), exist_ok=True)

        DIM_KEYS = {"x", "y", "w", "h"}

        def widget_to_xml(wd, indent=1):
            pad = "    " * indent
            skip = {"color", "children", "parent"}
            parts = []
            for k, v in wd.items():
                if k in skip:
                    continue
                # converte dimensões para dp
                if k in DIM_KEYS:
                    if isinstance(v, str):
                        parts.append(f'{k}="{v}"')
                    else:
                        parts.append(f'{k}="{self._px_to_dp(v)}dp"')
                else:
                    parts.append(f'{k}="{v}"')
            attrs = " ".join(parts)
            children = wd.get("children", [])
            if children:
                lines = [f"{pad}<{wd['type']} {attrs}>"]
                for child in children:
                    lines.extend(widget_to_xml(child, indent+1))
                lines.append(f"{pad}</{wd['type']}>")
            else:
                lines = [f"{pad}<{wd['type']} {attrs}/>"]
            return lines

        out = ['<?xml version="1.0" encoding="utf-8"?>', '<layout>']
        for wd in self.widgets:
            out.extend(widget_to_xml(wd))
        out.append('</layout>')
        with open(path,"w",encoding="utf-8") as f:
            f.write("\n".join(out))

    def _load_layout(self, path):
        try:
            import xml.etree.ElementTree as ET
            tree = ET.parse(path)
            COLOR_MAP = {
                "TextView":"#569cd6","Button":"#4ec9b0","View":"#858585",
                "ImageView":"#c586c0","EditText":"#dcdcaa","CheckBox":"#ce9178",
                "RadioButton":"#b5cea8","Switch":"#f44747","ProgressBar":"#007acc",
                "SeekBar":"#6a9955","Spinner":"#c586c0","ListView":"#569cd6",
                "LinearLayout":"#858585","FrameLayout":"#858585",
                "ScrollView":"#858585","CardView":"#6a9955","GridView":"#569cd6",
            }
            CONTAINERS = {"LinearLayout","FrameLayout","ScrollView",
                          "HorizontalScrollView","CardView","ListView","GridView"}

            def parse_el(el, parent=None):
                wd = dict(el.attrib)
                wd["type"]   = el.tag
                wd["color"]  = COLOR_MAP.get(el.tag, "#858585")
                wd["parent"] = id(parent) if parent else None
                for k in ("x","y","w","h"):
                    if k in wd:
                        # converte dp/sp/px → pixels do canvas
                        v = wd[k]
                        if isinstance(v, str) and v not in ("match_parent","wrap_content"):
                            wd[k] = self._dp_to_px(v)
                        else:
                            try: wd[k] = int(v)
                            except: pass
                if el.tag in CONTAINERS:
                    wd["children"] = []
                    for child_el in el:
                        child = parse_el(child_el, wd)
                        wd["children"].append(child)
                return wd

            for el in tree.getroot():
                self.widgets.append(parse_el(el))
            self._redraw()
            self._refresh_tree()
        except Exception as e:
            print(f"load_layout error: {e}")


    def _refresh_tree(self):
        """Atualiza painel de árvore de componentes."""
        if not hasattr(self, "_tree_widget") or self._tree_widget is None:
            return
        tv = self._tree_widget
        tv.delete(*tv.get_children())

        def insert(parent_id, widgets):
            for wd in widgets:
                t = wd["type"]
                label = f"{t}  [{wd.get('id','')}]"
                item_id = tv.insert(parent_id, "end", text=label,
                                    values=(id(wd),))
                if wd.get("children"):
                    insert(item_id, wd["children"])
                    tv.item(item_id, open=True)

        insert("", self.widgets)

    def _find_by_pyid(self, pyid, lst=None):
        if lst is None:
            lst = self.widgets
        for wd in lst:
            if id(wd) == pyid:
                return wd
            found = self._find_by_pyid(pyid, wd.get("children", []))
            if found:
                return found
        return None


    # ── zoom ──────────────────────────────────────────────────────────────────
    def _on_zoom(self, event):
        delta = 1 if event.delta > 0 else -1
        self._on_zoom_delta(delta)

    def _on_zoom_delta(self, delta):
        old = self._zoom
        self._zoom = max(0.25, min(4.0, self._zoom + delta * 0.1))
        if self.ide:
            self.ide.log(f"Zoom: {int(self._zoom*100)}%", "accent")
        self._redraw()

    def _zoom_reset(self, event=None):
        self._zoom = 1.0
        self._redraw()

    # ── grid/tema/régua ───────────────────────────────────────────────────────
    def _toggle_grid(self, event=None):
        self.show_grid = not self.show_grid
        if self.ide:
            self.ide.log(f"Grid: {'on' if self.show_grid else 'off'}", "accent")
        self._redraw()

    def _toggle_theme(self, event=None):
        self.preview_theme = "dark" if self.preview_theme == "light" else "light"
        if self.ide:
            self.ide.log(f"Tema: {self.preview_theme}", "accent")
        self._redraw()

    # ── lock ──────────────────────────────────────────────────────────────────
    def _toggle_lock(self, event=None):
        if not self.selected:
            return
        self.selected["locked"] = not self.selected.get("locked", False)
        state = "bloqueado" if self.selected["locked"] else "desbloqueado"
        if self.ide:
            self.ide.log(f"Widget {state}", "accent")
        self._redraw()

    # ── duplicate ─────────────────────────────────────────────────────────────
    def _duplicate(self, event=None):
        if not self.selected:
            return
        import copy
        new_wd = copy.deepcopy(self.selected)
        new_wd["id"] = new_wd["type"].lower() + str(len(self._all_widgets())+1)
        new_wd["x"] += 16
        new_wd["y"] += 16
        new_wd.pop("locked", None)
        self._push_history()
        self.widgets.append(new_wd)
        self.selected = new_wd
        self.selected_many = [new_wd]
        self._show_props(new_wd)
        self._redraw()
        self._refresh_tree()

    # ── agrupar ───────────────────────────────────────────────────────────────
    def _group_selected(self, event=None):
        if len(self.selected_many) < 2:
            return
        self._push_history()
        # calcula bounds do grupo
        xs = [w["x"] for w in self.selected_many]
        ys = [w["y"] for w in self.selected_many]
        x2s = [w["x"] + self._resolve_dim(w,"w") for w in self.selected_many]
        y2s = [w["y"] + self._resolve_dim(w,"h") for w in self.selected_many]
        gx, gy = min(xs)-8, min(ys)-8
        gw = max(x2s) - gx + 8
        gh = max(y2s) - gy + 8
        # cria LinearLayout container
        group = {
            "type": "LinearLayout",
            "id": f"group{len(self.widgets)+1}",
            "x": gx, "y": gy, "w": gw, "h": gh,
            "color": "#007acc",
            "orientation": "vertical",
            "bg": "#2d2d30", "fg": "#d4d4d4", "size": "14",
            "text": "", "parent": None,
            "children": []
        }
        # move filhos para dentro do grupo com posição relativa
        for w in self.selected_many:
            w["x"] -= gx
            w["y"] -= gy
            w["parent"] = id(group)
            group["children"].append(w)
            if w in self.widgets:
                self.widgets.remove(w)
        self.widgets.append(group)
        self.selected = group
        self.selected_many = [group]
        self._show_props(group)
        self._redraw()
        self._refresh_tree()
        if self.ide:
            self.ide.log(f"Agrupados {len(group['children'])} widgets", "accent")

    # ── color picker ──────────────────────────────────────────────────────────
    def _open_color_picker(self, key, var):
        try:
            import tkinter.colorchooser as cc
            current = var.get()
            if not current.startswith("#"):
                current = "#ffffff"
            color = cc.askcolor(color=current, title=f"Cor: {key}")
            if color and color[1]:
                var.set(color[1])
        except Exception as e:
            print(f"Color picker error: {e}")


if __name__ == "__main__":
    RootIDE()
