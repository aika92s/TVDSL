import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.Arrays;

public final class FunnyRunner {
    private FunnyRunner() {}

    // Преобразует аргумент командной строки в int или ImmutableIntArray.
    private static Object argument(Class<?> type, String text) {
        if (type == int.class) return Integer.valueOf(text);
        if (type != ImmutableIntArray.class || !text.startsWith("[") || !text.endsWith("]"))
            throw new IllegalArgumentException("expected an array in the form [1,2]");
        String contents = text.substring(1, text.length() - 1).trim();
        if (contents.isEmpty()) return ImmutableIntArray.of();

        String[] parts = contents.split(",", -1);
        int[] data = new int[parts.length];
        for (int i = 0; i < parts.length; ++i) data[i] = Integer.parseInt(parts[i].trim());
        return ImmutableIntArray.of(data);
    }

    // Превращает скалярный результат, массив или кортеж в текст для вывода.
    private static String display(Object result) {
        if (result instanceof int[]) return Arrays.toString((int[]) result);
        if (result instanceof ImmutableIntArray) {
            ImmutableIntArray array = (ImmutableIntArray) result;
            int[] elements = new int[array.length()];
            for (int i = 0; i < elements.length; ++i) elements[i] = array.get(i);
            return Arrays.toString(elements);
        }
        return result.toString();
    }

    // Находит статический метод по имени и числу аргументов и вызывает его.
    public static void main(String[] args) {
        try {
            Class<?> module = Class.forName(args[0]);
            for (Method method : module.getDeclaredMethods()) {
                int modifiers = method.getModifiers();
                if (!method.getName().equals(args[1]) || method.getParameterCount() != args.length - 2 ||
                    !Modifier.isPublic(modifiers) || !Modifier.isStatic(modifiers)) continue;
                Class<?>[] types = method.getParameterTypes();
                Object[] values = new Object[types.length];
                for (int i = 0; i < types.length; ++i) values[i] = argument(types[i], args[i + 2]);
                System.out.println(display(method.invoke(null, values)));
                return;
            }
            throw new IllegalArgumentException("no public method " + args[1] + " with " + (args.length - 2) + " argument(s)");
        } catch (InvocationTargetException error) {
            System.err.println(error.getCause());
            System.exit(3);
        } catch (ReflectiveOperationException | IllegalArgumentException error) {
            System.err.println(error.getMessage());
            System.exit(2);
        }
    }
}
