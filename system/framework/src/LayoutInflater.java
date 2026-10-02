package framework;
import java.io.*;
import java.util.*;
import javax.xml.parsers.*;
import org.w3c.dom.*;

public class LayoutInflater {
    public static class InflatedLayout {
        public int width=480, height=800, backgroundColor;
        public List<View> views=new ArrayList<>();
    }

    public static InflatedLayout inflate(String xmlPath) throws Exception {
        File f=new File(xmlPath);
        if(!f.exists()) throw new FileNotFoundException("Layout não encontrado: "+xmlPath);
        DocumentBuilderFactory dbf=DocumentBuilderFactory.newInstance();
        DocumentBuilder db=dbf.newDocumentBuilder();
        Document doc=db.parse(f);
        doc.getDocumentElement().normalize();
        Element root=doc.getDocumentElement();
        InflatedLayout result=new InflatedLayout();
        result.width=attrInt(root,"width",480);
        result.height=attrInt(root,"height",800);
        result.backgroundColor=Paint.parseColor(root.getAttribute("backgroundColor"));
        if(result.backgroundColor==0) result.backgroundColor=Paint.rgb(30,30,30);
        NodeList children=root.getChildNodes();
        for(int i=0;i<children.getLength();i++){
            Node node=children.item(i);
            if(node.getNodeType()!=Node.ELEMENT_NODE) continue;
            Element el=(Element)node;
            View view=createView(el.getTagName());
            if(view==null) continue;
            NamedNodeMap attrs=el.getAttributes();
            for(int j=0;j<attrs.getLength();j++){
                Attr attr=(Attr)attrs.item(j);
                view.applyAttr(attr.getName(),attr.getValue());
            }
            result.views.add(view);
        }
        return result;
    }

    public static void inflate(String xmlPath,Window window) throws Exception {
        InflatedLayout layout=inflate(xmlPath);
        window.setSize(layout.width,layout.height);
        window.setBackgroundColor(layout.backgroundColor);
        for(View v:layout.views) window.add(v);
    }

    private static View createView(String tag){
        switch(tag){
            // básicos
            case "View":                 return new View();
            case "TextView":             return new TextView();
            case "Button":               return new Button();
            case "ImageView":            return new ImageView();
            case "ImageButton":          return new ImageButton();
            case "EditText":             return new EditText();
            case "AutoCompleteTextView": return new AutoCompleteTextView();
            // seleção
            case "CheckBox":             return new CheckBox();
            case "RadioButton":          return new RadioButton();
            case "Switch":               return new Switch();
            case "ToggleButton":         return new ToggleButton();
            // entrada numérica / tempo
            case "SeekBar":              return new SeekBar();
            case "NumberPicker":         return new NumberPicker();
            case "TimePicker":           return new TimePicker();
            case "DatePicker":           return new DatePicker();
            case "RatingBar":            return new RatingBar();
            // progresso
            case "ProgressBar":          return new ProgressBar();
            // listas e grades
            case "ListView":             return new ListView();
            case "GridView":             return new GridView();
            case "Spinner":              return new Spinner();
            // scroll
            case "ScrollView":           return new ScrollView();
            case "HorizontalScrollView": return new HorizontalScrollView();
            // layouts
            case "LinearLayout":         return new LinearLayout();
            case "FrameLayout":          return new FrameLayout();
            // cards / decoração
            case "CardView":             return new CardView();
            case "CircleView":           return new CircleView();
            case "Divider":              return new Divider();
            case "Space":                return new Space();
            case "Badge":                return new Badge();
            case "Chip":                 return new Chip();
            // navegação
            case "TabView":              return new TabView();
            case "Toolbar":              return new Toolbar();
            case "BottomNavigationBar":  return new BottomNavigationBar();
            case "NavigationDrawer":     return new NavigationDrawer();
            case "ViewPager":            return new ViewPager();
            case "StatusBar":            return new StatusBar();
            // dialogs / overlays
            case "AlertDialog":          return new AlertDialog();
            case "BottomSheet":          return new BottomSheet();
            case "PopupMenu":            return new PopupMenu();
            case "Tooltip":              return new Tooltip();
            // tempo / relógio
            case "TextClock":            return new TextClock();
            // busca
            case "SearchView":           return new SearchView();
            // ações flutuantes
            case "FloatingActionButton": return new FloatingActionButton();
            // conteúdo expansível
            case "Accordion":            return new Accordion();
            default:
                System.err.println("LayoutInflater: tag desconhecida <"+tag+">");
                return null;
        }
    }

    private static int attrInt(Element el,String name,int def){
        String v=el.getAttribute(name); if(v.isEmpty()) return def;
        try{ return Integer.parseInt(v.trim()); }catch(Exception e){ return def; }
    }
}
