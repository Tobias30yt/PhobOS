/* PhobOS DOM facade. Native node handles are validated on every operation. */
(() => {
  'use strict';
  const native = globalThis.__dom;
  delete globalThis.__dom;
  const cache = new Map(), listeners = new Map();
  const wrap = id => id ? (cache.get(id) || new Element(id)) : null;
  const call = (op, id = 0, a = '', b = '') => native(op, id, a, b);
  const cssName = name => name.replace(/[A-Z]/g, c => '-' + c.toLowerCase());
  class Element {
    constructor(id) {
      Object.defineProperty(this, '_id', {value:id}); cache.set(id,this);
      const owner = this;
      this.style = new Proxy({}, {
        get(_, name) {
          if (name === 'cssText') return owner.getAttribute('style') || '';
          if (name === 'setProperty') return (key,value,priority='') => {
            owner.style[key] = String(value) + (priority === 'important' ? ' !important' : '');
          };
          const key = cssName(String(name));
          const values = (owner.getAttribute('style') || '').split(';');
          for (let i=values.length-1;i>=0;i--) {
            const colon=values[i].indexOf(':');
            if(values[i].slice(0,colon).trim()===key)return values[i].slice(colon+1).trim();
          }
          return '';
        },
        set(_, name, value) {
          if(name==='cssText')owner.setAttribute('style',String(value));
          else {
            const key=cssName(String(name));
            const parts=(owner.getAttribute('style')||'').split(';').filter(p=>p.split(':')[0].trim()!==key);
            parts.push(key+':'+String(value));owner.setAttribute('style',parts.join(';'));
          }
          return true;
        }
      });
      const tokens = () => (owner.className || '').split(/\s+/).filter(Boolean);
      this.classList = {
        contains: token => tokens().includes(token),
        add: (...items) => owner.className = [...new Set([...tokens(),...items])].join(' '),
        remove: (...items) => owner.className = tokens().filter(t=>!items.includes(t)).join(' '),
        toggle(token,force) { const add=force===undefined?!this.contains(token):!!force;
          if(add)this.add(token);else this.remove(token);return add; }
      };
    }
    get textContent(){return call('text',this._id);}
    set textContent(value){call('setText',this._id,String(value??''));}
    get innerText(){return this.textContent;}
    set innerText(value){this.textContent=value;}
    get innerHTML(){return call('html',this._id);}
    set innerHTML(value){call('setHTML',this._id,String(value));}
    get id(){return this.getAttribute('id')||'';}
    set id(value){this.setAttribute('id',value);}
    get className(){return this.getAttribute('class')||'';}
    set className(value){this.setAttribute('class',value);}
    get tagName(){return call('tag',this._id);}
    get parentNode(){return wrap(call('parent',this._id));}
    get children(){return call('children',this._id).map(wrap);}
    get firstElementChild(){return this.children[0]||null;}
    getAttribute(name){return call('attr',this._id,String(name));}
    setAttribute(name,value){call('setAttr',this._id,String(name),String(value));}
    removeAttribute(name){call('removeAttr',this._id,String(name));}
    querySelector(selector){return wrap(call('query',this._id,String(selector)));}
    querySelectorAll(selector){return call('queryAll',this._id,String(selector)).map(wrap);}
    appendChild(child){if(!(child instanceof Element))throw new TypeError('Expected a node');call('append',this._id,child._id);return child;}
    append(...children){for(const child of children)this.appendChild(child instanceof Element?child:document.createTextNode(String(child)));}
    remove(){call('remove',this._id);}
    addEventListener(type,fn){if(typeof fn!=='function')return;const key=this._id+':'+type;
      const list=listeners.get(key)||[];if(!list.includes(fn)){if(list.length>=16)throw new RangeError('Listener limit');list.push(fn);}listeners.set(key,list);}
    removeEventListener(type,fn){const key=this._id+':'+type;listeners.set(key,(listeners.get(key)||[]).filter(f=>f!==fn));}
    click(){dispatch(this._id,'click');}
  }
  const document = new Element(0);
  Object.defineProperties(document, {
    body:{get:()=>wrap(call('body'))}, head:{get:()=>wrap(call('head'))},
    documentElement:{get:()=>wrap(call('root'))},
    title:{get:()=>call('title'),set:v=>call('setTitle',0,String(v))},
    readyState:{get:()=>ready}, URL:{get:()=>call('url')}
  });
  document.getElementById = id => wrap(call('id',0,String(id)));
  document.createElement = name => wrap(call('create',0,String(name)));
  document.createTextNode = text => wrap(call('createText',0,String(text)));
  let ready='loading';
  function dispatch(id,type){
    const target=wrap(id)||document;
    const event={type,target,currentTarget:target,defaultPrevented:false,
      preventDefault(){this.defaultPrevented=true;},stopPropagation(){this.stopped=true;}};
    let node=target;
    for(let depth=0;node&&depth<128;depth++){
      event.currentTarget=node;
      const handler=node['on'+type];
      if(typeof handler==='function'){if(handler.call(node,event)===false)event.preventDefault();}
      else if(node._id){const source=node.getAttribute('on'+type);if(source&&new Function('event',source).call(node,event)===false)event.preventDefault();}
      for(const fn of [...(listeners.get(node._id+':'+type)||[])])fn.call(node,event);
      if(event.stopped||node===document)break;
      node=node.parentNode||document;
    }
    if(target===document){const handler=globalThis['on'+type];if(typeof handler==='function')handler.call(globalThis,event);}
    return event.defaultPrevented;
  }
  let nextTimer=1;const timers=new Map();
  function schedule(fn,delay,repeat,args){
    if(typeof fn!=='function')throw new TypeError('Timer callback must be a function');
    if(timers.size>=32)throw new RangeError('Timer limit');
    delay=Math.max(10,Math.min(60000,Number(delay)||0));const id=nextTimer++;
    timers.set(id,{fn,args,delay,repeat,due:call('now')+delay});return id;
  }
  Object.assign(globalThis, {document,Element,HTMLElement:Element,window:globalThis,self:globalThis,
    console:{log:(...args)=>call('log',0,args.map(String).join(' ')),warn:(...args)=>call('log',0,args.map(String).join(' ')),error:(...args)=>call('log',0,args.map(String).join(' '))},
    performance:{now:()=>call('now')},
    setTimeout:(fn,delay,...args)=>schedule(fn,delay,false,args),
    setInterval:(fn,delay,...args)=>schedule(fn,delay,true,args),
    clearTimeout:id=>timers.delete(id),clearInterval:id=>timers.delete(id),
    addEventListener:(type,fn)=>document.addEventListener(type,fn),
    removeEventListener:(type,fn)=>document.removeEventListener(type,fn),
    __dispatch:dispatch,
    __ready:()=>{ready='interactive';dispatch(0,'DOMContentLoaded');ready='complete';dispatch(0,'load');},
    __pump:()=>{const now=call('now');let count=0;for(const [id,t] of [...timers])if(t.due<=now&&count++<8){if(t.repeat)t.due=now+t.delay;else timers.delete(id);t.fn(...t.args);}}
  });
})();
