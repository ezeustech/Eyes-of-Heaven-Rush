"""Party preview. Only this page can opt a launcher into a network match."""
import os
from pathlib import Path
import time
from rush_party import Profile, Party, addresses


class PartyPage:
    def __init__(self, launcher, colors):
        self.app = launcher
        self.colors = colors
        self.party = None
        self.launched = False
        self.error = ''
        self.profile = Profile(Path(os.getenv('APPDATA') or Path.home())/'Eyes-of-Heaven-Rush'/'Party')
        self.ips = ['Internet', *addresses()]
        self.name = launcher.tk.StringVar(value=self.profile.name)
        self.ip = launcher.tk.StringVar(value='Internet')
        self.code = launcher.tk.StringVar()
        self.friend = launcher.tk.StringVar()
        self.alias = launcher.tk.StringVar()
        self.seats = launcher.tk.StringVar()
        self.info = launcher.tk.StringVar()
        self.notice = launcher.tk.StringVar()
        self.last = None

    def build(self):
        a, c = self.app, self.colors
        page = a.page('party','Party & friends','Bizarre Odyssey    /    Online co-op preview    /    Two players, independent cameras')
        tk, ttk = a.tk, a.ttk
        def row():
            f = tk.Frame(card,bg=c['card'])
            f.grid(row=a.next_row(card), column=0,columnspan=2,sticky='ew',pady=4)
            return f

        def label(f, text, color='text'):
            kw = dict(text=text) if isinstance(text,str) else dict(textvariable=text)
            tk.Label(f,bg=c['card'],fg=c[color],font=a.font_ui_sm,anchor='w',**kw).pack(side='left',padx=(0,9))

        def button(f, title, action, main=False):
            btn = a.pill(f,title,lambda:self.try_it(action),'primary' if main else 'secondary',padding=(13,7))
            btn.pack(side='left',padx=(0,7))
            return btn

        def field(f, var, width, readonly=False):
            box = ttk.Entry(f,textvariable=var,width=width,state='readonly' if readonly else 'normal')
            box.pack(side='left',padx=(0,10))
            return box

        card = a.section(page, '01    /    Private party')
        f = row()
        label(f,'Display name')
        self.name_box = field(f,self.name,17)
        label(f,'Host via','muted')
        self.network = ttk.Combobox(f,textvariable=self.ip,values=self.ips,width=17)
        self.network.pack(side='left',padx=(0,10))
        self.host = button(f,'Host party',lambda:self.connect(True),True)
        f = row()
        label(f,'Invite code')
        self.input = field(f,self.code,36)
        self.join = button(f,'Join party',lambda:self.connect(False))
        self.input.bind('<Return>',lambda _:self.try_it(lambda:self.connect(False)) if not self.active() else None)
        self.copy_btn = button(f,'Copy invite',lambda:self.copy(self.party.invite))
        f = row()
        label(f,self.info,'highlight')
        f = row()
        label(f,self.seats)
        f = row()
        self.ready = button(f,'Ready',self.toggle,True)
        self.start = button(f,'Start together',self.launch,True)
        self.save_peer = button(f,'Add teammate',self.add_peer)
        self.leave_btn = button(f,'Leave party',self.leave)
        label(row(),'Ready allows the host to start both games. Open Free Battle on each PC.','muted')
        label(row(),'Host opens Odyssey with Square or F. Guest picks a fighter and costume, then confirms Ready.','muted')

        card = a.section(page,'02    /    Friends')
        f = row()
        label(f,'My friend code','muted')
        label(f,self.profile.code,'highlight')
        button(f,'Copy friend code',lambda:self.copy(self.profile.code))
        f = row()
        label(f,'Friend code')
        field(f,self.friend,21)
        label(f,'Name')
        field(f,self.alias,15)
        button(f,'Add friend',self.add)
        label(row(),self.notice,'highlight')
        self.list = tk.Frame(card,bg=c['card'])
        self.list.grid(row=a.next_row(card),column=0,columnspan=2,sticky='ew')
        self.redraw()

    def redraw(self):
        for child in self.list.winfo_children():
            child.destroy()
        a,c = self.app,self.colors
        if not self.profile.friends:
            a.tk.Label(self.list,text='No saved friends yet. Add a code or save a connected teammate.',
                       font=a.font_ui_sm,bg=c['card'],fg=c['muted']).pack(anchor='w')
        for key,name in sorted(self.profile.friends.items(),key=lambda x:x[1].casefold()):
            here = self.party and self.party.active and self.party.peer and self.party.peer[0]==key
            f=a.tk.Frame(self.list,bg=c['card'])
            f.pack(fill='x',pady=4)
            a.tk.Label(f,text=name+'     '+key+('     •  In party' if here else ''),
                       fg=c['highlight' if here else 'text'],font=a.font_ui_sm,bg=c['card']).pack(side='left')
            def remove(k=key):
                self.profile.remove(k)
                self.notice.set('Friend removed.')
                self.redraw()
            a.pill(f,'Remove',lambda fn=remove:self.try_it(fn),padding=(10,5)).pack(side='right')
            if not self.active():
                a.pill(f,'Host for friend',lambda k=key:self.try_it(lambda:self.connect(True,k)),
                       padding=(10,5)).pack(side='right',padx=6)

    def try_it(self, action):
        try:
            self.error = ''
            action()
        except (OSError,ValueError) as error:
            self.error = str(error)
            self.notice.set(self.error)
        self.poll()

    def add(self):
        if not self.alias.get().strip():
            raise ValueError('Enter a name for your friend.')
        self.profile.add(self.friend.get(),self.alias.get())
        self.friend.set('')
        self.alias.set('')
        self.notice.set('Friend saved on this PC.')
        self.redraw()

    def add_peer(self):
        self.profile.add(*self.party.peer)
        self.notice.set('Teammate saved.')
        self.redraw()

    def copy(self, value):
        if not value:
            return
        self.app.root.clipboard_clear()
        self.app.root.clipboard_append(value)
        self.notice.set('Code copied.')
    def active(self):
        return bool(self.party and self.party.active)

    def connect(self, host, expected=None):
        if self.app.updating or self.app.importing or self.app.process or self.active():
            raise ValueError('Close the game and leave the current party first.')
        token = '' if host else self.code.get().strip()
        if not host and not token:
            try:
                clip = self.app.root.clipboard_get().strip()
            except self.app.tk.TclError:
                clip = ''
            if not clip.startswith(('R1-','R2-')):
                raise ValueError('Paste a party invite to join.')
            token = clip
        self.profile.save(self.name.get())
        self.name.set(self.profile.name)
        self.party = Party(self.profile)
        self.launched = False
        self.notice.set('')
        self.code.set('')
        self.party.open(self.ip.get().strip(),token,expected=expected)

    def leave(self):
        if self.party:
            self.party.leave()
        self.party = None
        self.launched = False
        self.code.set('')

    def toggle(self):
        p = self.party
        if p and p.active and p.peer and not p.started:
            if not p.ready and not self.app.party_available():
                return
            p.ready = not p.ready

    def launch(self):
        if self.launched or not self.active():
            return
        if not self.app.party_available():
            self.leave()
            return
        if self.party.host:
            self.party.start()
        self.launched = True
        self.app.play(party=self.party)
        if not self.app.process:
            self.leave()

    def poll(self):
        p = self.party
        live = self.active()
        peer = p.peer if live else None
        if live and p.started and not p.host and not self.launched:
            self.launch()
            return
        previous = self.last
        if self.last != (live,peer):
            self.last = (live,peer)
            self.redraw()
        if live and p.host and self.code.get()!=p.invite:
            self.code.set(p.invite)
        elif not live and previous and previous[0]:
            self.code.set('')
        text = (p.status if p else 'Host online or copy an invite and click Join party.')
        if live and p.invite:
            t = max(0,int(p.expiry-time.monotonic()))
            who = self.profile.friends.get(p.expected,'a friend')
            text = f'Waiting for {who}    /    Code expires in {t//60}:{t%60:02d}'
        status = 'Internet uses a shared relay and tries a direct connection. Only share codes privately.'
        if peer:
            code,name = peer
            label = self.profile.friends.get(code,name)
            seat = 'P1' if p.host else 'P2'
            text = f'Connected   /   {label}    {code}    /    '+('Saved friend' if code in self.profile.friends else 'New teammate')
            status = f'You ({seat})    '+('Ready' if p.ready else 'Waiting')+'     ·     '+label+'    '+('Ready' if p.theirs else 'Waiting')
            if p.started:
                status = 'In session    /    Keep this launcher open.'
            if p.route:
                status += '     /     '+p.route
        self.info.set(self.error or text)
        self.seats.set(status)
        can = live and bool(peer) and not p.started
        free = not live and not self.app.process and not self.app.updating and not self.app.importing
        for btn,on in [(self.host,free),(self.join,free),(self.leave_btn,bool(p)),
                       (self.copy_btn,live and p.invite),(self.ready,can),
                       (self.start,can and p.host and p.ready and p.theirs),
                       (self.save_peer,peer and peer[0] not in self.profile.friends)]:
            btn.configure(state='normal' if on else 'disabled')
        self.ready.configure(text='Unready' if live and p.ready and not p.started else 'Ready')
        self.network.configure(state='disabled' if live else 'normal')
        for box in (self.input,self.name_box):
            box.configure(state='readonly' if live else 'normal')
